// The BAAS id_token Nextendo builds for the game (runtime/net/idtoken.h; docs/NEXTENDO.md, B4).
//
// The game does not verify the signature itself (it forwards the token to NEX, which does), but the shape still has to
// be Nintendo's: header {"alg":"RS256","typ":"JWT"}, the claims in the reference's order, RS256 with PKCS#1 v1.5, and
// base64url without padding. Nothing here talks to the network or keeps state: the service owns the key, the ids and
// the cache, so a test can build a token and check every byte.
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <mbedtls/base64.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha256.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "../platform.h"
#include "idtoken.h"

#define ID_TOKEN_TTL 10800  // 3 hours: exp = iat + this
#define ID_KEY_BITS 2048

static void id_why(char *why, size_t wcap, const char *fmt, ...) {
    va_list ap;
    if (!why || !wcap) return;
    va_start(ap, fmt);
    vsnprintf(why, wcap, fmt, ap);
    va_end(ap);
}

// ------------------------------------------------------------------ a small growable JSON buffer
typedef struct {
    char *p;
    size_t len, cap;
    bool failed;
} Str;

static bool str_reserve(Str *s, size_t extra) {
    if (s->failed) return false;
    if (extra > SIZE_MAX - s->len - 1) {
        s->failed = true;
        return false;
    }
    size_t need = s->len + extra + 1;
    if (need <= s->cap) return true;
    size_t cap = s->cap ? s->cap : 128;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    char *p = realloc(s->p, cap);
    if (!p) {
        s->failed = true;
        return false;
    }
    s->p = p;
    s->cap = cap;
    return true;
}

static void str_add(Str *s, const char *data, size_t n) {
    if (n == 0) return;
    if (!str_reserve(s, n)) return;
    memcpy(s->p + s->len, data, n);
    s->len += n;
    s->p[s->len] = 0;
}

static void str_adds(Str *s, const char *text) { str_add(s, text, strlen(text)); }

static void str_addc(Str *s, char c) { str_add(s, &c, 1); }

// A JSON string. The nx2 token is opaque: quotes, backslashes and every control character are escaped, and bytes above
// 0x1F (UTF-8) pass through as they are.
static void str_json(Str *s, const char *text) {
    str_addc(s, '"');
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        switch (*p) {
        case '"': str_adds(s, "\\\""); break;
        case '\\': str_adds(s, "\\\\"); break;
        case '\b': str_adds(s, "\\b"); break;
        case '\f': str_adds(s, "\\f"); break;
        case '\n': str_adds(s, "\\n"); break;
        case '\r': str_adds(s, "\\r"); break;
        case '\t': str_adds(s, "\\t"); break;
        default:
            if (*p < 0x20) {
                char esc[7];
                snprintf(esc, sizeof esc, "\\u%04x", *p);
                str_adds(s, esc);
            } else {
                str_addc(s, (char)*p);
            }
        }
    }
    str_addc(s, '"');
}

static void hex32(char out[33], const uint8_t in[16]) {
    for (int i = 0; i < 16; i++) snprintf(out + 2 * i, 3, "%02x", in[i]);
}

// RSA private operations blind with random bytes; mbedTLS insists on an RNG even for PKCS#1 v1.5. arc4random is the
// OS's CSPRNG (rand_s on Windows), the same source the install ids use.
static int id_rng(void *ctx, unsigned char *out, size_t len) {
    (void)ctx;
    for (size_t i = 0; i < len; i += 4) {
        uint32_t r = arc4random();
        size_t n = len - i < 4 ? len - i : 4;
        memcpy(out + i, &r, n);
    }
    return 0;
}

static void uuid4(char out[37]) {
    uint8_t b[16];
    for (int i = 0; i < 16; i += 4) {
        uint32_t r = arc4random();
        memcpy(b + i, &r, 4);
    }
    b[6] = (uint8_t)((b[6] & 0x0f) | 0x40);  // version 4
    b[8] = (uint8_t)((b[8] & 0x3f) | 0x80);  // RFC 4122 variant
    snprintf(out, 37,
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1], b[2], b[3], b[4],
             b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

// base64url without padding (RFC 7515). The caller frees *out.
static bool b64url(const uint8_t *in, size_t n, char **out, size_t *out_len) {
    size_t need = 0;
    int ret = mbedtls_base64_encode(NULL, 0, &need, in, n);
    if (ret != MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL && ret != 0) return false;
    if (need == 0) need = 1;
    char *text = malloc(need);
    if (!text) return false;
    ret = mbedtls_base64_encode((unsigned char *)text, need, &need, in, n);
    if (ret != 0) {
        free(text);
        return false;
    }
    size_t len = strlen(text);  // mbedTLS NUL-terminates when the buffer has room
    while (len && text[len - 1] == '=') len--;
    for (size_t i = 0; i < len; i++) {
        if (text[i] == '+') text[i] = '-';
        else if (text[i] == '/') text[i] = '_';
    }
    text[len] = 0;
    *out = text;
    *out_len = len;
    return true;
}

// ------------------------------------------------------------------ the token
bool idtoken_build(const IdTokenInput *in, const mbedtls_pk_context *key, char *out, size_t cap, size_t *len,
                   char *why, size_t wcap) {
    if (why && wcap) why[0] = 0;
    if (len) *len = 0;
    if (!in || !key || !len) {
        id_why(why, wcap, "bad arguments");
        return false;
    }
    if (!in->nx2 || !in->nx2[0]) {
        id_why(why, wcap, "no nx2 token");
        return false;
    }
    if (!in->tv || !in->tv[0]) {
        id_why(why, wcap, "no game display version");
        return false;
    }
    if (!mbedtls_pk_can_do(key, MBEDTLS_PK_RSA) || mbedtls_pk_get_bitlen(key) != ID_KEY_BITS) {
        id_why(why, wcap, "the signing key is not RSA %d", ID_KEY_BITS);
        return false;
    }

    time_t now = in->iat ? (time_t)in->iat : time(NULL);
    long long exp = (long long)now + ID_TOKEN_TTL;

    Str payload = {0};
    char hex[33], jti[37], num[80];
    hex32(hex, in->sub);
    uuid4(jti);
    str_adds(&payload,
             "{\"iss\":\"https://e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com\",\"aud\":\"ed9e2f05d286f7b8\","
             "\"typ\":\"id_token\",\"sub\":\"");
    str_adds(&payload, hex);
    str_adds(&payload, "\",\"jti\":\"");
    str_adds(&payload, jti);
    str_adds(&payload, "\",\"di\":\"");
    hex32(hex, in->di);
    str_adds(&payload, hex);
    str_adds(&payload, "\",\"bs:did\":\"");
    str_adds(&payload, hex);
    str_adds(&payload, "\",\"sn\":\"XAW10000000000\",\"hm\":true,\"tv\":");
    str_json(&payload, in->tv);
    str_adds(&payload, ",\"nnex\":");
    str_json(&payload, in->nx2);
    snprintf(num, sizeof num, ",\"iat\":%lld,\"exp\":%lld}", (long long)now, exp);
    str_adds(&payload, num);
    if (payload.failed) {
        free(payload.p);
        id_why(why, wcap, "out of memory");
        return false;
    }

    static const char header_text[] = "{\"alg\":\"RS256\",\"typ\":\"JWT\"}";
    char *h64 = NULL, *p64 = NULL, *s64 = NULL;
    size_t hlen = 0, plen = 0, slen = 0;
    bool ok = false;
    unsigned char *signing = NULL;
    unsigned char sig[MBEDTLS_PK_SIGNATURE_MAX_SIZE];
    size_t sig_len = 0;
    if (!b64url((const uint8_t *)header_text, sizeof header_text - 1, &h64, &hlen)) {
        id_why(why, wcap, "can't encode the header");
        goto done;
    }
    if (!b64url((const uint8_t *)payload.p, payload.len, &p64, &plen)) {
        id_why(why, wcap, "can't encode the claims");
        goto done;
    }
    signing = malloc(hlen + 1 + plen);
    if (!signing) {
        id_why(why, wcap, "out of memory");
        goto done;
    }
    memcpy(signing, h64, hlen);
    signing[hlen] = '.';
    memcpy(signing + hlen + 1, p64, plen);

    unsigned char hash[32];
    if (mbedtls_sha256(signing, hlen + 1 + plen, hash, 0) != 0) {
        id_why(why, wcap, "SHA-256 failed");
        goto done;
    }
    // RSA private operations blind with this RNG; PKCS#1 v1.5 itself adds no randomness.
    int ret = mbedtls_pk_sign((mbedtls_pk_context *)key, MBEDTLS_MD_SHA256, hash, sizeof hash, sig, sizeof sig,
                              &sig_len, id_rng, NULL);
    if (ret != 0) {
        id_why(why, wcap, "signing failed (%d)", ret);
        goto done;
    }
    if (!b64url(sig, sig_len, &s64, &slen)) {
        id_why(why, wcap, "can't encode the signature");
        goto done;
    }

    {
        size_t total = hlen + 1 + plen + 1 + slen;
        *len = total;
        if (!out || cap < total + 1) {
            id_why(why, wcap, "output buffer too small (%zu bytes and a terminator)", total);
            goto done;
        }
        memcpy(out, h64, hlen);
        out[hlen] = '.';
        memcpy(out + hlen + 1, p64, plen);
        out[hlen + 1 + plen] = '.';
        memcpy(out + hlen + 1 + plen + 1, s64, slen);
        out[total] = 0;
        ok = true;
    }

done:
    free(payload.p);
    free(h64);
    free(p64);
    free(s64);
    free(signing);
    return ok;
}

// ------------------------------------------------------------------ the per-install key
static bool key_generate(mbedtls_pk_context *key, char *why, size_t wcap) {
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_pk_context made;
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_pk_init(&made);

    static const unsigned char personal[] = "super-odyssey-idtoken";
    int ret = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, personal, sizeof personal - 1);
    if (ret != 0) {
        id_why(why, wcap, "entropy/DRBG initialisation failed (%d)", ret);
        goto fail;
    }
    ret = mbedtls_pk_setup(&made, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA));
    if (ret != 0) {
        id_why(why, wcap, "RSA key setup failed (%d)", ret);
        goto fail;
    }
    mbedtls_rsa_context *rsa = mbedtls_pk_rsa(made);
    mbedtls_rsa_set_padding(rsa, MBEDTLS_RSA_PKCS_V15, MBEDTLS_MD_SHA256);
    ret = mbedtls_rsa_gen_key(rsa, mbedtls_ctr_drbg_random, &drbg, ID_KEY_BITS, 65537);
    if (ret != 0) {
        id_why(why, wcap, "RSA key generation failed (%d)", ret);
        goto fail;
    }
    *key = made;
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    return true;

fail:
    mbedtls_pk_free(&made);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    return false;
}

static bool key_write(const char *path, const mbedtls_pk_context *key, char *why, size_t wcap) {
    unsigned char pem[4096];
    int ret = mbedtls_pk_write_key_pem(key, pem, sizeof pem);
    if (ret != 0) {
        id_why(why, wcap, "can't encode the key as PEM (%d)", ret);
        return false;
    }
    size_t n = strlen((const char *)pem);
#ifdef _WIN32
    FILE *f = fopen(path, "wb");  // Windows: a normal file, as the brief says
    if (!f) {
        id_why(why, wcap, "can't create %s", path);
        return false;
    }
    bool ok = fwrite(pem, 1, n, f) == n;
    if (fclose(f) != 0) ok = false;
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        id_why(why, wcap, "can't create %s", path);
        return false;
    }
    FILE *f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        remove(path);
        id_why(why, wcap, "can't create %s", path);
        return false;
    }
    bool ok = fwrite(pem, 1, n, f) == n;
    if (fclose(f) != 0) ok = false;
    if (ok) chmod(path, 0600);
#endif
    if (!ok) {
        remove(path);
        id_why(why, wcap, "can't write %s", path);
    }
    return ok;
}

bool idtoken_key_load_or_create(const char *path, mbedtls_pk_context *key, char *why, size_t wcap) {
    if (why && wcap) why[0] = 0;
    if (!path || !*path || !key) {
        id_why(why, wcap, "bad arguments");
        return false;
    }

    FILE *f = fopen(path, "rb");
    if (f) {
        bool ok = false;
        unsigned char *buf = NULL;
        if (fseek(f, 0, SEEK_END) != 0) {
            id_why(why, wcap, "can't read %s", path);
            goto loaded;
        }
        long size = ftell(f);
        if (size <= 0 || size > 1024 * 1024) {
            id_why(why, wcap, "%s is not a plausible PEM key file", path);
            goto loaded;
        }
        if (fseek(f, 0, SEEK_SET) != 0) {
            id_why(why, wcap, "can't read %s", path);
            goto loaded;
        }
        buf = malloc((size_t)size + 1);
        if (!buf) {
            id_why(why, wcap, "out of memory");
            goto loaded;
        }
        if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
            id_why(why, wcap, "can't read %s", path);
            goto loaded;
        }
        buf[size] = 0;
        int ret = mbedtls_pk_parse_key(key, buf, (size_t)size + 1, NULL, 0, NULL, NULL);
        if (ret != 0) {
            id_why(why, wcap, "the key file %s is not a readable private key (%d)", path, ret);
            mbedtls_pk_free(key);
            mbedtls_pk_init(key);
            goto loaded;
        }
        if (!mbedtls_pk_can_do(key, MBEDTLS_PK_RSA) || mbedtls_pk_get_bitlen(key) != ID_KEY_BITS) {
            id_why(why, wcap, "the key file %s is not an RSA %d key", path, ID_KEY_BITS);
            mbedtls_pk_free(key);
            mbedtls_pk_init(key);
            goto loaded;
        }
        ok = true;
loaded:
        free(buf);
        fclose(f);
        if (!ok) return false;
#ifndef _WIN32
        chmod(path, 0600);  // (an older file created with a wider umask is tightened too)
#endif
        return true;
    }
    if (errno != ENOENT) {
        id_why(why, wcap, "can't read %s", path);
        return false;
    }

    mbedtls_pk_context made;
    mbedtls_pk_init(&made);
    if (!key_generate(&made, why, wcap)) {
        mbedtls_pk_free(&made);
        return false;
    }
    if (!key_write(path, &made, why, wcap)) {
        mbedtls_pk_free(&made);
        return false;
    }
    *key = made;
    return true;
}

// ------------------------------------------------------------------ the per-install random ids
static bool ids_read(const char *path, uint8_t sub[16], uint8_t di[16], char *why, size_t wcap) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        id_why(why, wcap, "can't read %s", path);
        return false;
    }
    uint8_t buf[32];
    bool ok = fread(buf, 1, sizeof buf, f) == sizeof buf && fgetc(f) == EOF;
    fclose(f);
    if (!ok) {
        id_why(why, wcap, "%s is not exactly %zu bytes", path, sizeof buf);
        return false;
    }
    memcpy(sub, buf, 16);
    memcpy(di, buf + 16, 16);
    return true;
}

static bool ids_write(const char *path, const uint8_t sub[16], const uint8_t di[16], char *why, size_t wcap) {
    uint8_t buf[32];
    memcpy(buf, sub, 16);
    memcpy(buf + 16, di, 16);
#ifdef _WIN32
    FILE *f = fopen(path, "wb");
    if (!f) {
        id_why(why, wcap, "can't create %s", path);
        return false;
    }
    bool ok = fwrite(buf, 1, sizeof buf, f) == sizeof buf;
    if (fclose(f) != 0) ok = false;
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        id_why(why, wcap, "can't create %s", path);
        return false;
    }
    FILE *f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        remove(path);
        id_why(why, wcap, "can't create %s", path);
        return false;
    }
    bool ok = fwrite(buf, 1, sizeof buf, f) == sizeof buf;
    if (fclose(f) != 0) ok = false;
    if (ok) chmod(path, 0600);
#endif
    if (!ok) {
        remove(path);
        id_why(why, wcap, "can't write %s", path);
    }
    return ok;
}

bool idtoken_ids_load_or_create(const char *path, uint8_t sub[16], uint8_t di[16], char *why, size_t wcap) {
    if (why && wcap) why[0] = 0;
    if (!path || !*path || !sub || !di) {
        id_why(why, wcap, "bad arguments");
        return false;
    }
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return ids_read(path, sub, di, why, wcap);
    }
    if (errno != ENOENT) {
        id_why(why, wcap, "can't read %s", path);
        return false;
    }

    uint8_t made_sub[16], made_di[16];
    for (int i = 0; i < 16; i += 4) {
        uint32_t r = arc4random();
        memcpy(made_sub + i, &r, 4);
        r = arc4random();
        memcpy(made_di + i, &r, 4);
    }
    memcpy(sub, made_sub, 16);
    memcpy(di, made_di, 16);
    return ids_write(path, sub, di, why, wcap);
}
