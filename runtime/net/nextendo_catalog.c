// Nextendo's signed game catalog (runtime/net/nextendo_catalog.h). The JSON reader here is deliberately small and
// bounded: the catalog is shallow, every value is checked for its type, and nesting deeper than 64 levels is refused
// rather than risking the stack. The Ed25519 check is over the base64-decoded payload bytes, as the integration guide
// says; the payload is parsed only after the signature is good.
#define _POSIX_C_SOURCE 200809L
#include "nextendo_catalog.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#define SEP "\\"
#else
#include <sys/stat.h>
#include <unistd.h>
#define SEP "/"
#endif

#include "https.h"
#include "monocypher-ed25519.h"
#include "paths.h"
#include "rt.h"

#define CATALOG_URL "https://nextendo.network/service-catalog/v1/game-catalog"
#define CATALOG_KEY_ID "catalog-key-1"

static void set_why(char *why, size_t cap, const char *fmt, ...) {
    if (!why || !cap) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(why, cap, fmt, ap);
    va_end(ap);
}
static bool fail_why(char *why, size_t cap, const char *msg) {
    set_why(why, cap, "%s", msg);
    return false;
}

// ------------------------------------------------------------------ a bounded JSON reader
typedef struct {
    const char *p, *end;
    char *why;
    size_t cap;
    int depth;
} J;

static bool j_fail(J *j, const char *msg) {
    if (j->why && j->cap && !j->why[0]) snprintf(j->why, j->cap, "%s", msg);
    return false;
}

static void j_ws(J *j) {
    while (j->p < j->end && (*j->p == ' ' || *j->p == '\t' || *j->p == '\r' || *j->p == '\n')) j->p++;
}

static bool j_expect(J *j, char c) {
    j_ws(j);
    if (j->p >= j->end || *j->p != c) return j_fail(j, "truncated or invalid JSON");
    j->p++;
    return true;
}

static int j_hex(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// One character of a JSON string: 1 for a character (its UTF-8 bytes in out), 0 at the closing quote, -1 on an error,
// -2 for a NUL (which no catalog string may hold). \u escapes are decoded, surrogate pairs included; raw UTF-8 bytes
// pass through untouched.
static int j_str_next(J *j, unsigned char out[4], int *n) {
    if (j->p >= j->end) {
        j_fail(j, "truncated string");
        return -1;
    }
    unsigned char c = (unsigned char)*j->p++;
    if (c == '"') return 0;
    if (c < 0x20) {
        j_fail(j, "a control character in a string");
        return -1;
    }
    if (c != '\\') {
        out[0] = c;
        *n = 1;
        return 1;
    }
    if (j->p >= j->end) {
        j_fail(j, "truncated escape");
        return -1;
    }
    unsigned char e = (unsigned char)*j->p++;
    switch (e) {
    case '"': c = '"'; break;
    case '\\': c = '\\'; break;
    case '/': c = '/'; break;
    case 'b': c = '\b'; break;
    case 'f': c = '\f'; break;
    case 'n': c = '\n'; break;
    case 'r': c = '\r'; break;
    case 't': c = '\t'; break;
    case 'u': break;
    default: j_fail(j, "invalid string escape"); return -1;
    }
    if (e != 'u') {
        out[0] = c;
        *n = 1;
        return 1;
    }
    int cp = 0;
    for (int i = 0; i < 4; i++) {
        if (j->p >= j->end) {
            j_fail(j, "truncated \\u escape");
            return -1;
        }
        int h = j_hex((unsigned char)*j->p++);
        if (h < 0) {
            j_fail(j, "invalid \\u escape");
            return -1;
        }
        cp = cp * 16 + h;
    }
    if (cp >= 0xd800 && cp <= 0xdbff) {
        if (j->end - j->p < 6 || j->p[0] != '\\' || j->p[1] != 'u') {
            j_fail(j, "a high surrogate without its pair");
            return -1;
        }
        j->p += 2;
        int lo = 0;
        for (int i = 0; i < 4; i++) {
            if (j->p >= j->end) {
                j_fail(j, "truncated surrogate pair");
                return -1;
            }
            int h = j_hex((unsigned char)*j->p++);
            if (h < 0) {
                j_fail(j, "invalid surrogate pair");
                return -1;
            }
            lo = lo * 16 + h;
        }
        if (lo < 0xdc00 || lo > 0xdfff) {
            j_fail(j, "invalid surrogate pair");
            return -1;
        }
        cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
    } else if (cp >= 0xdc00 && cp <= 0xdfff) {
        j_fail(j, "a low surrogate without its pair");
        return -1;
    }
    if (cp == 0) {
        j_fail(j, "a NUL in a string");
        return -2;
    }
    if (cp < 0x80) {
        out[0] = (unsigned char)cp;
        *n = 1;
    } else if (cp < 0x800) {
        out[0] = (unsigned char)(0xc0 | (cp >> 6));
        out[1] = (unsigned char)(0x80 | (cp & 0x3f));
        *n = 2;
    } else if (cp < 0x10000) {
        out[0] = (unsigned char)(0xe0 | (cp >> 12));
        out[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3f));
        out[2] = (unsigned char)(0x80 | (cp & 0x3f));
        *n = 3;
    } else {
        out[0] = (unsigned char)(0xf0 | (cp >> 18));
        out[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3f));
        out[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3f));
        out[3] = (unsigned char)(0x80 | (cp & 0x3f));
        *n = 4;
    }
    return 1;
}

static bool j_string_buf(J *j, char *out, size_t cap) {
    j_ws(j);
    if (!j_expect(j, '"')) return false;
    size_t n = 0;
    if (out && cap) out[0] = 0;
    for (;;) {
        unsigned char bytes[4];
        int bn = 0;
        int r = j_str_next(j, bytes, &bn);
        if (r == 0) break;
        if (r < 0) return false;
        if (n + (size_t)bn >= cap) return j_fail(j, "a string is too long");
        memcpy(out + n, bytes, (size_t)bn);
        n += (size_t)bn;
    }
    if (out && cap) out[n] = 0;
    return true;
}

static bool j_string_skip(J *j) {
    j_ws(j);
    if (!j_expect(j, '"')) return false;
    for (;;) {
        unsigned char bytes[4];
        int bn = 0;
        int r = j_str_next(j, bytes, &bn);
        if (r == 0) return true;
        if (r < 0) return false;
    }
}

static char *j_string_dup(J *j, size_t *len) {
    j_ws(j);
    if (!j_expect(j, '"')) return NULL;
    size_t n = 0, cap = 64;
    char *out = malloc(cap);
    if (!out) {
        j_fail(j, "out of memory");
        return NULL;
    }
    for (;;) {
        unsigned char bytes[4];
        int bn = 0;
        int r = j_str_next(j, bytes, &bn);
        if (r == 0) break;
        if (r < 0) {
            free(out);
            return NULL;
        }
        if (n + (size_t)bn + 1 > cap) {
            size_t nc = cap;
            while (nc < n + (size_t)bn + 1) {
                if (nc > SIZE_MAX / 2) {
                    free(out);
                    j_fail(j, "a string is too long");
                    return NULL;
                }
                nc *= 2;
            }
            char *nb = realloc(out, nc);
            if (!nb) {
                free(out);
                j_fail(j, "out of memory");
                return NULL;
            }
            out = nb;
            cap = nc;
        }
        memcpy(out + n, bytes, (size_t)bn);
        n += (size_t)bn;
    }
    out[n] = 0;
    if (len) *len = n;
    return out;
}

static bool j_skip_number(J *j) {
    const char *p = j->p;
    if (p < j->end && *p == '-') p++;
    if (p >= j->end) return j_fail(j, "truncated number");
    if (*p == '0') {
        p++;
    } else if (*p >= '1' && *p <= '9') {
        while (p < j->end && *p >= '0' && *p <= '9') p++;
    } else {
        return j_fail(j, "invalid number");
    }
    if (p < j->end && *p == '.') {
        p++;
        if (p >= j->end || *p < '0' || *p > '9') return j_fail(j, "invalid fraction");
        while (p < j->end && *p >= '0' && *p <= '9') p++;
    }
    if (p < j->end && (*p == 'e' || *p == 'E')) {
        p++;
        if (p < j->end && (*p == '+' || *p == '-')) p++;
        if (p >= j->end || *p < '0' || *p > '9') return j_fail(j, "invalid exponent");
        while (p < j->end && *p >= '0' && *p <= '9') p++;
    }
    j->p = p;
    return true;
}

static bool j_int64(J *j, int64_t *out) {
    j_ws(j);
    const char *p = j->p;
    bool neg = false;
    if (p < j->end && *p == '-') {
        neg = true;
        p++;
    }
    if (p >= j->end || *p < '0' || *p > '9') return j_fail(j, "expected an integer");
    if (*p == '0' && p + 1 < j->end && p[1] >= '0' && p[1] <= '9') return j_fail(j, "invalid integer");
    int64_t v = 0;
    while (p < j->end && *p >= '0' && *p <= '9') {
        int d = *p - '0';
        if (v > (INT64_MAX - d) / 10) return j_fail(j, "an integer is too large");
        v = v * 10 + d;
        p++;
    }
    j->p = p;
    *out = neg ? -v : v;
    return true;
}

static bool j_bool(J *j, bool *out) {
    j_ws(j);
    if (j->end - j->p >= 4 && !memcmp(j->p, "true", 4)) {
        j->p += 4;
        *out = true;
        return true;
    }
    if (j->end - j->p >= 5 && !memcmp(j->p, "false", 5)) {
        j->p += 5;
        *out = false;
        return true;
    }
    return j_fail(j, "expected true or false");
}

static bool j_skip_value(J *j) {
    j_ws(j);
    if (j->p >= j->end) return j_fail(j, "truncated JSON");
    char c = *j->p;
    if (c == '"') return j_string_skip(j);
    if (c == '{') {
        if (++j->depth > 64) return j_fail(j, "JSON nested too deeply");
        j->p++;
        j_ws(j);
        if (j->p < j->end && *j->p == '}') {
            j->p++;
            j->depth--;
            return true;
        }
        for (;;) {
            if (!j_string_skip(j) || !j_expect(j, ':') || !j_skip_value(j)) return false;
            j_ws(j);
            if (j->p < j->end && *j->p == ',') {
                j->p++;
                continue;
            }
            if (j->p < j->end && *j->p == '}') {
                j->p++;
                j->depth--;
                return true;
            }
            return j_fail(j, "expected , or }");
        }
    }
    if (c == '[') {
        if (++j->depth > 64) return j_fail(j, "JSON nested too deeply");
        j->p++;
        j_ws(j);
        if (j->p < j->end && *j->p == ']') {
            j->p++;
            j->depth--;
            return true;
        }
        for (;;) {
            if (!j_skip_value(j)) return false;
            j_ws(j);
            if (j->p < j->end && *j->p == ',') {
                j->p++;
                continue;
            }
            if (j->p < j->end && *j->p == ']') {
                j->p++;
                j->depth--;
                return true;
            }
            return j_fail(j, "expected , or ]");
        }
    }
    if (c == 't' || c == 'f' || c == 'n') {
        const char *lit = c == 't' ? "true" : c == 'f' ? "false" : "null";
        size_t n = strlen(lit);
        if (j->end - j->p < (ptrdiff_t)n || memcmp(j->p, lit, n)) return j_fail(j, "invalid JSON literal");
        j->p += n;
        return true;
    }
    if (c == '-' || (c >= '0' && c <= '9')) return j_skip_number(j);
    return j_fail(j, "invalid JSON value");
}

// Object/array iteration. Return 1 for another member, 0 for the end, -1 for an error.
static int j_object_more(J *j, char *key, size_t cap) {
    j_ws(j);
    if (j->p >= j->end) {
        j_fail(j, "truncated object");
        return -1;
    }
    if (*j->p == '}') {
        j->p++;
        return 0;
    }
    if (!j_string_buf(j, key, cap) || !j_expect(j, ':')) return -1;
    return 1;
}
static int j_object_after(J *j) {
    j_ws(j);
    if (j->p < j->end && *j->p == ',') {
        j->p++;
        return 1;
    }
    if (j->p < j->end && *j->p == '}') {
        j->p++;
        return 0;
    }
    j_fail(j, "expected , or }");
    return -1;
}
static int j_array_begin(J *j) {
    j_ws(j);
    if (!j_expect(j, '[')) return -1;
    j_ws(j);
    if (j->p < j->end && *j->p == ']') {
        j->p++;
        return 0;
    }
    return 1;
}
static int j_array_after(J *j) {
    j_ws(j);
    if (j->p < j->end && *j->p == ',') {
        j->p++;
        return 1;
    }
    if (j->p < j->end && *j->p == ']') {
        j->p++;
        return 0;
    }
    j_fail(j, "expected , or ]");
    return -1;
}
static bool j_end(J *j) {
    j_ws(j);
    if (j->p != j->end) return j_fail(j, "trailing data after the JSON value");
    return true;
}

// ------------------------------------------------------------------ base64
static int b64_value(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
static bool b64_space(unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static bool b64_decode(const char *s, size_t n, uint8_t **out, size_t *outlen, char *why, size_t cap) {
    *out = NULL;
    *outlen = 0;
    if (!s) return fail_why(why, cap, "missing base64 text");
    if (n > SIZE_MAX / 4 * 3) return fail_why(why, cap, "base64 text is too large");
    uint8_t *buf = malloc(n / 4 * 3 + 4);
    if (!buf) return fail_why(why, cap, "out of memory");
    int q[4];
    int qn = 0;
    size_t o = 0;
    bool ended = false;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (b64_space(c)) continue;
        if (ended) {
            free(buf);
            return fail_why(why, cap, "base64 data after its padding");
        }
        if (c == '=') {
            if (qn < 2) {
                free(buf);
                return fail_why(why, cap, "misplaced base64 padding");
            }
            q[qn++] = -1;
            if (qn == 4) {
                if (q[0] < 0 || q[1] < 0 || (q[2] < 0 && q[3] >= 0)) {
                    free(buf);
                    return fail_why(why, cap, "invalid base64 padding");
                }
                buf[o++] = (uint8_t)((q[0] << 2) | (q[1] >> 4));
                if (q[2] >= 0) {
                    buf[o++] = (uint8_t)((q[1] << 4) | (q[2] >> 2));
                    if (q[3] >= 0) buf[o++] = (uint8_t)((q[2] << 6) | q[3]);
                }
                ended = true;
                qn = 0;
            }
            continue;
        }
        int v = b64_value(c);
        if (v < 0) {
            free(buf);
            return fail_why(why, cap, "invalid base64 character");
        }
        q[qn++] = v;
        if (qn == 4) {
            buf[o++] = (uint8_t)((q[0] << 2) | (q[1] >> 4));
            buf[o++] = (uint8_t)((q[1] << 4) | (q[2] >> 2));
            buf[o++] = (uint8_t)((q[2] << 6) | q[3]);
            qn = 0;
        }
    }
    if (!ended) {
        if (qn == 1 || (qn == 2 && (q[0] < 0 || q[1] < 0)) ||
            (qn == 3 && (q[0] < 0 || q[1] < 0 || q[2] < 0))) {
            free(buf);
            return fail_why(why, cap, "truncated base64 text");
        }
        if (qn == 2) {
            buf[o++] = (uint8_t)((q[0] << 2) | (q[1] >> 4));
        } else if (qn == 3) {
            buf[o++] = (uint8_t)((q[0] << 2) | (q[1] >> 4));
            buf[o++] = (uint8_t)((q[1] << 4) | (q[2] >> 2));
        }
    }
    buf[o] = 0;
    *out = buf;
    *outlen = o;
    return true;
}

// ------------------------------------------------------------------ ISO 8601 UTC and versions
static int64_t days_from_civil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}
static bool leap(int64_t y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
static int month_days(int64_t y, int m) {
    static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && leap(y) ? 29 : d[m - 1];
}

static bool get_digits(const char **p, const char *end, int n, int *out) {
    int v = 0;
    for (int i = 0; i < n; i++) {
        if (*p >= end || **p < '0' || **p > '9') return false;
        v = v * 10 + (**p - '0');
        (*p)++;
    }
    *out = v;
    return true;
}

static bool parse_iso_utc(const char *s, int64_t *out) {
    const char *p = s, *end = s + strlen(s);
    int y, mo, d, h, mi, se;
    if (!get_digits(&p, end, 4, &y) || p >= end || *p++ != '-') return false;
    if (!get_digits(&p, end, 2, &mo) || p >= end || *p++ != '-') return false;
    if (!get_digits(&p, end, 2, &d)) return false;
    if (p >= end || (*p != 'T' && *p != 't')) return false;
    p++;
    if (!get_digits(&p, end, 2, &h) || p >= end || *p++ != ':') return false;
    if (!get_digits(&p, end, 2, &mi) || p >= end || *p++ != ':') return false;
    if (!get_digits(&p, end, 2, &se)) return false;
    if (p < end && *p == '.') {
        p++;
        if (p >= end || *p < '0' || *p > '9') return false;
        while (p < end && *p >= '0' && *p <= '9') p++;
    }
    if (p >= end) return false;
    if (*p == 'Z' || *p == 'z') {
        p++;
    } else if ((*p == '+' || *p == '-') && end - p >= 6 && p[1] == '0' && p[2] == '0' && p[3] == ':' && p[4] == '0' &&
               p[5] == '0') {
        p += 6;  // (only UTC itself: no other offset is the catalog's time)
    } else if ((*p == '+' || *p == '-') && end - p >= 5 && p[1] == '0' && p[2] == '0' && p[3] == '0' && p[4] == '0') {
        p += 5;
    } else {
        return false;
    }
    if (p != end) return false;
    if (y < 1 || mo < 1 || mo > 12 || d < 1 || d > month_days(y, mo) || h > 23 || mi > 59 || se > 60) return false;
    int64_t days = days_from_civil(y, (unsigned)mo, (unsigned)d);
    if (days > (INT64_MAX - 86400) / 86400) return false;
    *out = days * 86400 + h * 3600 + mi * 60 + se;
    return true;
}

static bool parse_unix_string(const char *s, int64_t *out) {
    if (!s || !*s) return false;
    int64_t v = 0;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        int d = *p - '0';
        if (v > (INT64_MAX - d) / 10) return false;
        v = v * 10 + d;
    }
    *out = v;
    return true;
}

// Dotted numbers. Missing trailing parts are 0, nothing else is (no prefixes).
static bool version_parts(const char *s, int64_t *v, int *n) {
    if (!s || !*s) return false;
    int count = 0;
    const char *p = s;
    for (;;) {
        if (count >= 16 || *p < '0' || *p > '9') return false;
        int64_t x = 0;
        int digits = 0;
        while (*p >= '0' && *p <= '9') {
            int d = *p - '0';
            if (x > (INT64_MAX - d) / 10) return false;
            x = x * 10 + d;
            p++;
            digits++;
        }
        if (!digits) return false;
        v[count++] = x;
        if (!*p) break;
        if (*p != '.') return false;
        p++;
        if (!*p) return false;
    }
    *n = count;
    return true;
}

static bool version_equal(const char *a, const char *b) {
    int64_t x[16], y[16];
    int nx, ny;
    if (!version_parts(a, x, &nx) || !version_parts(b, y, &ny)) return false;
    int n = nx > ny ? nx : ny;
    for (int i = 0; i < n; i++) {
        int64_t xv = i < nx ? x[i] : 0, yv = i < ny ? y[i] : 0;
        if (xv != yv) return false;
    }
    return true;
}

static bool hex16(const char *s) {
    if (!s || strlen(s) != 16) return false;
    for (int i = 0; i < 16; i++)
        if (!isxdigit((unsigned char)s[i])) return false;
    return true;
}

static bool same_ascii(const char *a, const char *b) {
    for (;; a++, b++) {
        char x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
        char y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
        if (x != y) return false;
        if (!x) return true;
    }
}

// ------------------------------------------------------------------ catalog payload
static bool parse_title_ids(J *j, CatalogGame *g) {
    int a = j_array_begin(j);
    if (a <= 0) {
        if (a == 0) j_fail(j, "a game has no title_ids");
        return a > 0;
    }
    for (;;) {
        if (g->ntitle_ids >= CATALOG_MAX_TITLE_IDS) return j_fail(j, "a game has too many title_ids");
        char id[64];
        if (!j_string_buf(j, id, sizeof id)) return false;
        if (!hex16(id)) return j_fail(j, "a title id is not 16 hex digits");
        memcpy(g->title_ids[g->ntitle_ids], id, 17);
        g->ntitle_ids++;
        int m = j_array_after(j);
        if (m < 0) return false;
        if (!m) break;
    }
    return true;
}

static bool parse_accepted(J *j, CatalogGame *g) {
    int a = j_array_begin(j);
    if (a < 0) return false;
    if (a == 0) return true;
    for (;;) {
        if (g->naccepted >= CATALOG_MAX_VERSIONS) return j_fail(j, "too many accepted versions");
        if (!j_string_buf(j, g->accepted[g->naccepted], CATALOG_VERSION_LEN)) return false;
        g->naccepted++;
        int m = j_array_after(j);
        if (m < 0) return false;
        if (!m) break;
    }
    return true;
}

// The object loop reads a key with j_object_more, parses its value, then asks j_object_after whether another key follows.
static bool parse_versions_obj(J *j, CatalogGame *g, bool *have_policy, bool *have_accepted, bool *have_recommended) {
    if (!j_expect(j, '{')) return false;
    char key[64];
    int m = j_object_more(j, key, sizeof key);
    while (m == 1) {
        if (!strcmp(key, "policy")) {
            if (!j_string_buf(j, g->policy, sizeof g->policy)) return false;
            *have_policy = true;
        } else if (!strcmp(key, "accepted")) {
            if (!parse_accepted(j, g)) return false;
            *have_accepted = true;
        } else if (!strcmp(key, "recommended")) {
            if (!j_string_buf(j, g->recommended, sizeof g->recommended)) return false;
            *have_recommended = true;
        } else if (!j_skip_value(j)) {
            return false;
        }
        m = j_object_after(j);
        if (m == 1) m = j_object_more(j, key, sizeof key);
    }
    return m == 0;
}

static bool parse_game(J *j, CatalogGame *g) {
    if (!j_expect(j, '{')) return false;
    bool have_enabled = false, have_versions = false, have_policy = false, have_accepted = false,
         have_recommended = false;
    char key[64];
    int m = j_object_more(j, key, sizeof key);
    while (m == 1) {
        if (!strcmp(key, "title_ids")) {
            if (!parse_title_ids(j, g)) return false;
        } else if (!strcmp(key, "name")) {
            if (!j_string_buf(j, g->name, sizeof g->name)) return false;
        } else if (!strcmp(key, "enabled")) {
            if (!j_bool(j, &g->enabled)) return false;
            have_enabled = true;
        } else if (!strcmp(key, "versions")) {
            if (!parse_versions_obj(j, g, &have_policy, &have_accepted, &have_recommended)) return false;
            have_versions = true;
        } else if (!j_skip_value(j)) {
            return false;
        }
        m = j_object_after(j);
        if (m == 1) m = j_object_more(j, key, sizeof key);
    }
    if (m < 0) return false;
    if (!g->ntitle_ids) return j_fail(j, "a game has no title_ids");
    if (!have_enabled) return j_fail(j, "a game has no enabled field");
    if (!have_versions || !have_policy || !have_accepted || !have_recommended)
        return j_fail(j, "a game has no complete versions field");
    return true;
}

static bool parse_games(J *j, Catalog *out) {
    int a = j_array_begin(j);
    if (a < 0) return false;
    if (a == 0) return true;
    for (;;) {
        if (out->ngames >= CATALOG_MAX_GAMES) return j_fail(j, "the catalog has too many games");
        CatalogGame *g = &out->games[out->ngames];
        memset(g, 0, sizeof *g);
        if (!parse_game(j, g)) return false;
        out->ngames++;
        int m = j_array_after(j);
        if (m < 0) return false;
        if (!m) break;
    }
    return true;
}

static bool parse_expires(J *j, int64_t *out) {
    j_ws(j);
    if (j->p < j->end && *j->p == '"') {
        char text[64];
        if (!j_string_buf(j, text, sizeof text)) return false;
        if (parse_iso_utc(text, out) || parse_unix_string(text, out)) return true;
        return j_fail(j, "expires_at is not an ISO 8601 UTC time or Unix seconds");
    }
    return j_int64(j, out);
}

static bool parse_payload(const char *json, size_t len, int64_t now, Catalog *out, char *why, size_t cap) {
    J j = {json, json + len, why, cap, 0};
    memset(out, 0, sizeof *out);
    bool have_doc = false, have_rev = false, have_exp = false, have_games = false;
    int64_t revision = 0, expires = 0;
    char doc[32] = {0};
    if (!j_expect(&j, '{')) return false;
    char key[64];
    int m = j_object_more(&j, key, sizeof key);
    while (m == 1) {
        if (!strcmp(key, "document_type")) {
            if (!j_string_buf(&j, doc, sizeof doc)) return false;
            have_doc = true;
        } else if (!strcmp(key, "revision")) {
            if (!j_int64(&j, &revision)) return false;
            have_rev = true;
        } else if (!strcmp(key, "expires_at")) {
            if (!parse_expires(&j, &expires)) return false;
            have_exp = true;
        } else if (!strcmp(key, "games")) {
            out->ngames = 0;
            if (!parse_games(&j, out)) return false;
            have_games = true;
        } else if (!j_skip_value(&j)) {
            return false;
        }
        m = j_object_after(&j);
        if (m == 1) m = j_object_more(&j, key, sizeof key);
    }
    if (m < 0) return false;
    if (!j_end(&j)) return false;
    if (!have_doc) return j_fail(&j, "document_type is missing");
    if (strcmp(doc, "game_catalog") != 0) return j_fail(&j, "document_type is not game_catalog");
    if (!have_rev) return j_fail(&j, "revision is missing");
    if (revision < 1) return j_fail(&j, "revision is below 1");
    if (!have_exp) return j_fail(&j, "expires_at is missing");
    if (expires <= now) return j_fail(&j, "the catalog is expired");
    if (!have_games) return j_fail(&j, "the catalog has no games field");
    snprintf(out->document_type, sizeof out->document_type, "%s", doc);
    out->revision = revision;
    out->expires_at = expires;
    return true;
}

// ------------------------------------------------------------------ envelope and verification
typedef struct {
    char key_id[64];
    char *payload;
    size_t payload_len;
    char *signature;
    size_t signature_len;
} Envelope;

static bool parse_envelope(const char *json, size_t len, Envelope *e, char *why, size_t cap) {
    memset(e, 0, sizeof *e);
    J j = {json, json + len, why, cap, 0};
    if (!j_expect(&j, '{')) return false;
    char key[64];
    int m = j_object_more(&j, key, sizeof key);
    while (m == 1) {
        if (!strcmp(key, "key_id")) {
            if (!j_string_buf(&j, e->key_id, sizeof e->key_id)) return false;
        } else if (!strcmp(key, "payload")) {
            free(e->payload);
            e->payload = j_string_dup(&j, &e->payload_len);
            if (!e->payload) return false;
        } else if (!strcmp(key, "signature")) {
            free(e->signature);
            e->signature = j_string_dup(&j, &e->signature_len);
            if (!e->signature) return false;
        } else if (!j_skip_value(&j)) {
            return false;
        }
        m = j_object_after(&j);
        if (m == 1) m = j_object_more(&j, key, sizeof key);
    }
    if (m < 0) return false;
    if (!j_end(&j)) return false;
    if (!e->payload) return j_fail(&j, "the envelope has no payload");
    if (!e->signature) return j_fail(&j, "the envelope has no signature");
    return true;
}

static const char NEXTENDO_PUBKEY_B64[] = "xI+atR6VesrCH89ZDZD4t3WQLcYOFEhk5F0HLMzgWk4=";

static pthread_once_t g_pk_once = PTHREAD_ONCE_INIT;
static uint8_t g_pk[32];
static bool g_pk_ok;

static void pk_init(void) {
    uint8_t *p = NULL;
    size_t n = 0;
    char why[64] = {0};
    if (b64_decode(NEXTENDO_PUBKEY_B64, strlen(NEXTENDO_PUBKEY_B64), &p, &n, why, sizeof why) && n == 32) {
        memcpy(g_pk, p, 32);
        g_pk_ok = true;
    }
    free(p);
}

const uint8_t *nextendo_catalog_pubkey(void) {
    pthread_once(&g_pk_once, pk_init);
    return g_pk_ok ? g_pk : NULL;
}

bool catalog_parse_verify(const char *json, size_t len, int64_t now_unix, const uint8_t pubkey[32], Catalog *out,
                          char *why, size_t cap) {
    if (why && cap) why[0] = 0;
    if (!out) return fail_why(why, cap, "no catalog output");
    memset(out, 0, sizeof *out);
    if (!json || !len) return fail_why(why, cap, "the catalog is empty");
    if (!pubkey) return fail_why(why, cap, "no public key");

    Envelope e;
    if (!parse_envelope(json, len, &e, why, cap)) {
        free(e.payload);
        free(e.signature);
        return false;
    }
    bool ok = false;
    uint8_t *payload = NULL, *sig = NULL;
    size_t payload_len = 0, sig_len = 0;
    if (strcmp(e.key_id, CATALOG_KEY_ID) != 0) {
        set_why(why, cap, "wrong key_id");
        goto done;
    }
    if (!b64_decode(e.payload, e.payload_len, &payload, &payload_len, why, cap)) goto done;
    if (!b64_decode(e.signature, e.signature_len, &sig, &sig_len, why, cap)) goto done;
    if (sig_len != 64) {
        set_why(why, cap, "the signature is not 64 bytes");
        goto done;
    }
    if (crypto_ed25519_check(sig, pubkey, payload, payload_len) != 0) {
        set_why(why, cap, "the signature does not match");
        goto done;
    }
    if (!parse_payload((const char *)payload, payload_len, now_unix, out, why, cap)) goto done;
    ok = true;
done:
    free(payload);
    free(sig);
    free(e.payload);
    free(e.signature);
    if (!ok) memset(out, 0, sizeof *out);
    return ok;
}

// ------------------------------------------------------------------ verdicts
const CatalogGame *catalog_find_game(const Catalog *c, const char *title_id_hex16) {
    if (!c || !title_id_hex16 || !hex16(title_id_hex16)) return NULL;
    for (int i = 0; i < c->ngames; i++)
        for (int k = 0; k < c->games[i].ntitle_ids; k++)
            if (same_ascii(c->games[i].title_ids[k], title_id_hex16)) return &c->games[i];
    return NULL;
}

CatalogVerdict catalog_check_game(const Catalog *c, const char *title_id_hex16, const char *display_version) {
    const CatalogGame *g = catalog_find_game(c, title_id_hex16);
    if (!g) return CATALOG_NOT_LISTED;
    if (!g->enabled) return CATALOG_DISABLED;
    if (strcmp(g->policy, "exact") != 0) return CATALOG_WRONG_VERSION;
    for (int i = 0; i < g->naccepted; i++)
        if (version_equal(display_version, g->accepted[i])) return CATALOG_ACCEPTED;
    return CATALOG_WRONG_VERSION;
}

void catalog_accepted_text(const CatalogGame *g, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!g) return;
    size_t n = 0;
    for (int i = 0; i < g->naccepted; i++) {
        int w = snprintf(out + n, cap - n, "%s%s", i ? ", " : "", g->accepted[i]);
        if (w < 0 || (size_t)w >= cap - n) {
            out[cap - 1] = 0;
            return;
        }
        n += (size_t)w;
    }
}

// ------------------------------------------------------------------ cache and fetch
static bool catalog_path(char *path, size_t cap) {
    const char *root = rt_data_root();
    if (!root || !*root) return false;
    char dir[1024];
    int n = snprintf(dir, sizeof dir, "%s%snextendo", root, SEP);
    if (n < 0 || (size_t)n >= sizeof dir) return false;
#ifdef _WIN32
    if (_mkdir(dir) != 0 && errno != EEXIST) return false;
#else
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) return false;
#endif
    n = snprintf(path, cap, "%s%sgame-catalog.json", dir, SEP);
    return n > 0 && (size_t)n < cap;
}

static char *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long n = ftell(f);
    if (n < 0 || n > (8 << 20) || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    char *p = malloc((size_t)n + 1);
    if (!p) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(p, 1, (size_t)n, f);
    fclose(f);
    if (got != (size_t)n) {
        free(p);
        return NULL;
    }
    p[n] = 0;
    *len = (size_t)n;
    return p;
}

static bool write_cache(const char *path, const char *data, size_t len) {
    char tmp[1200];
    int n = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof tmp) return false;
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, len, f) == len;
    if (fflush(f) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        remove(tmp);
        return false;
    }
    remove(path);  // (Windows' rename does not replace)
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

static pthread_mutex_t g_refresh_lock = PTHREAD_MUTEX_INITIALIZER;

static bool catalog_refresh_locked(Catalog *out, char *why, size_t cap) {
    if (why && cap) why[0] = 0;
    const uint8_t *pk = nextendo_catalog_pubkey();
    if (!pk) return fail_why(why, cap, "the baked-in catalog key is invalid");

    char path[1200];
    bool have_path = catalog_path(path, sizeof path);
    time_t now = time(NULL);
    if (have_path) {
        size_t n = 0;
        char *raw = read_file(path, &n);
        if (raw) {
            bool ok = catalog_parse_verify(raw, n, (int64_t)now, pk, out, why, cap);
            free(raw);
            if (ok) return true;
            // (a damaged or expired cache is replaced by the fetch below)
        }
    }

    HttpsResponse r = {0};
    if (!https_request("GET", CATALOG_URL, NULL, 0, NULL, 0, 4 << 20, &r, why, cap)) return false;
    if (r.status != 200) {
        set_why(why, cap, "the catalog request answered %d", r.status);
        https_response_free(&r);
        return false;
    }
    bool ok = catalog_parse_verify(r.body, r.len, (int64_t)time(NULL), pk, out, why, cap);
    if (ok && have_path && !write_cache(path, r.body, r.len)) LOG("[nextendo] couldn't cache the catalog\n");
    https_response_free(&r);
    if (ok && why && cap) why[0] = 0;
    return ok;
}

// One refresh at a time: two threads would otherwise race on the cache's temporary file. (The verdict's own lock is
// held outside this one, so the order is always verdict lock, then refresh lock.)
static bool catalog_refresh_into(Catalog *out, char *why, size_t cap) {
    pthread_mutex_lock(&g_refresh_lock);
    bool ok = catalog_refresh_locked(out, why, cap);
    pthread_mutex_unlock(&g_refresh_lock);
    return ok;
}

bool nextendo_catalog_refresh(char *why, size_t cap) {
    Catalog c;
    return catalog_refresh_into(&c, why, cap);
}

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static Catalog g_catalog;
static bool g_have_catalog;

CatalogVerdict nextendo_catalog_verdict(const char *title_id_hex16, const char *display_version, char *accepted,
                                        size_t accepted_cap, char *why, size_t cap) {
    if (accepted && accepted_cap) accepted[0] = 0;
    if (why && cap) why[0] = 0;
    pthread_mutex_lock(&g_lock);
    int64_t now = (int64_t)time(NULL);
    if (!g_have_catalog || g_catalog.expires_at <= now) {
        Catalog c;
        if (!catalog_refresh_into(&c, why, cap)) {
            g_have_catalog = false;
            pthread_mutex_unlock(&g_lock);
            return CATALOG_NOT_LISTED;  // (no catalog, no online: fail closed)
        }
        g_catalog = c;
        g_have_catalog = true;
    }
    const CatalogGame *g = catalog_find_game(&g_catalog, title_id_hex16);
    CatalogVerdict v = catalog_check_game(&g_catalog, title_id_hex16, display_version);
    catalog_accepted_text(g, accepted, accepted_cap);
    pthread_mutex_unlock(&g_lock);
    return v;
}
