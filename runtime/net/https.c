// One blocking HTTPS request (runtime/net/https.h). Curl on Linux and macOS, WinHTTP on Windows; see the header for
// the rules. The curl config is written to an unlinked temporary file and handed to curl as stdin, so the headers and
// body (tokens) never appear in the process list, and a failed write can never raise SIGPIPE.
#define _POSIX_C_SOURCE 200809L
#include "https.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rt.h"

// ------------------------------------------------------------------ small helpers
static void set_why(char *why, size_t cap, const char *fmt, ...) {
    if (!why || !cap) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(why, cap, fmt, ap);
    va_end(ap);
}

static bool ascii_https(const char *s) {
    static const char p[] = "https://";
    if (!s) return false;
    for (int i = 0; p[i]; i++) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c != p[i]) return false;
    }
    return true;
}

static bool token_char(unsigned char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return true;
    return c && strchr("!#$%&'*+-.^_`|~", c) != NULL;
}

static bool valid_method(const char *s) {
    if (!s || !*s) return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if (!token_char(*p)) return false;
    return true;
}

static bool valid_url(const char *s) {
    if (!ascii_https(s)) return false;
    const char *h = s + 8;
    if (!*h || *h == '/' || *h == '?' || *h == '#') return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if (*p <= 0x20 || *p == 0x7f) return false;  // (curl config newlines and control bytes: refused)
    return true;
}

// The host and path of url for the one log line: no query string (it can carry an authorization code), no userinfo.
static void url_host_path(const char *url, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!url) return;
    const char *p = strstr(url, "://");
    if (!p) return;
    p += 3;
    const char *ae = p;
    while (*ae && *ae != '/' && *ae != '?' && *ae != '#') ae++;
    const char *host = p;
    for (const char *q = p; q < ae; q++)
        if (*q == '@') host = q + 1;
    size_t hn = (size_t)(ae - host);
    if (!hn) return;
    int w = snprintf(out, cap, "%.*s", (int)hn, host);
    if (w < 0 || (size_t)w >= cap) {
        out[cap - 1] = 0;
        return;
    }
    if (*ae != '/') {
        if ((size_t)w + 1 < cap) {
            out[w] = '/';
            out[w + 1] = 0;
        }
        return;
    }
    const char *pe = ae;
    while (*pe && *pe != '?' && *pe != '#') pe++;
    size_t pn = (size_t)(pe - ae);
    if ((size_t)w + pn + 1 > cap) pn = cap - (size_t)w - 1;
    memcpy(out + w, ae, pn);
    out[w + pn] = 0;
}

static void log_call(const char *method, const char *url, int status) {
    char where[512];
    url_host_path(url, where, sizeof where);
    LOG("[https] %s %s -> %d\n", valid_method(method) ? method : "?", where[0] ? where : "?", status);
}

// ------------------------------------------------------------------ curl config text
typedef struct {
    char *p;
    size_t n, cap;
    bool oom;
} Buf;

static void b_reserve(Buf *b, size_t extra) {
    if (b->oom) return;
    if (extra > SIZE_MAX - b->n - 1) {
        b->oom = true;
        return;
    }
    size_t need = b->n + extra + 1;
    if (need <= b->cap) return;
    size_t nc = b->cap ? b->cap : 256;
    while (nc < need) {
        if (nc > SIZE_MAX / 2) {
            b->oom = true;
            return;
        }
        nc *= 2;
    }
    char *np = realloc(b->p, nc);
    if (!np) {
        b->oom = true;
        return;
    }
    b->p = np;
    b->cap = nc;
}

static void b_put(Buf *b, const char *s, size_t n) {
    b_reserve(b, n);
    if (b->oom) return;
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
}
static void b_puts(Buf *b, const char *s) { b_put(b, s, strlen(s)); }
static void b_putc(Buf *b, char c) { b_put(b, &c, 1); }

static void b_printf(Buf *b, const char *fmt, ...) {
    char tmp[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0 || b->oom) {
        b->oom = true;
        return;
    }
    if ((size_t)n < sizeof tmp) {
        b_put(b, tmp, (size_t)n);
        return;
    }
    b_reserve(b, (size_t)n);
    if (b->oom) return;
    va_start(ap, fmt);
    vsnprintf(b->p + b->n, (size_t)n + 1, fmt, ap);
    va_end(ap);
    b->n += (size_t)n;
}

// A quoted curl config value. Curl's config parser understands \\ \" \n \r \t \v inside quotes; every other byte is
// copied as is. A NUL cannot be represented (curl config values are C strings), and an HTTP header value may not hold
// a newline or another control byte.
static bool b_quoted(Buf *b, const char *s, size_t n, bool header_value) {
    b_putc(b, '"');
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (!c) return false;
        if (header_value && (c == '\r' || c == '\n' || (c < 0x20 && c != '\t') || c == 0x7f)) return false;
        switch (c) {
        case '"': b_puts(b, "\\\""); break;
        case '\\': b_puts(b, "\\\\"); break;
        case '\n': b_puts(b, "\\n"); break;
        case '\r': b_puts(b, "\\r"); break;
        case '\t': b_puts(b, "\\t"); break;
        case '\v': b_puts(b, "\\v"); break;
        default: b_putc(b, (char)c); break;
        }
    }
    b_putc(b, '"');
    return !b->oom;
}

char *https_curl_config(const char *method, const char *url, const HttpsHeader *hdrs, int nhdrs, const char *body,
                        size_t body_len, size_t limit, const char *header_file, char *why, size_t cap) {
    if (why && cap) why[0] = 0;
    if (!valid_method(method)) {
        set_why(why, cap, "invalid HTTP method");
        return NULL;
    }
    if (!valid_url(url)) {
        set_why(why, cap, "the URL must be https://");
        return NULL;
    }
    if (nhdrs < 0 || (nhdrs && !hdrs)) {
        set_why(why, cap, "invalid header list");
        return NULL;
    }
    if (body_len && !body) {
        set_why(why, cap, "a body length without a body");
        return NULL;
    }
    if (!header_file || !*header_file) {
        set_why(why, cap, "no header file");
        return NULL;
    }

    // Check every header before writing anything, so a refusal leaves no half config that curl could run.
    for (int i = 0; i < nhdrs; i++) {
        const char *name = hdrs[i].name, *value = hdrs[i].value;
        if (!name || !*name || !value) {
            set_why(why, cap, "a header without a name or value");
            return NULL;
        }
        for (const unsigned char *p = (const unsigned char *)name; *p; p++)
            if (!token_char(*p)) {
                set_why(why, cap, "invalid header name");
                return NULL;
            }
        for (const unsigned char *p = (const unsigned char *)value; *p; p++)
            if (*p == '\r' || *p == '\n' || (*p < 0x20 && *p != '\t') || *p == 0x7f) {
                set_why(why, cap, "a header value holds a newline or control character");
                return NULL;
            }
    }

    Buf b = {0};
    b_puts(&b, "url = ");
    b_quoted(&b, url, strlen(url), false);
    b_puts(&b, "\nrequest = ");
    b_quoted(&b, method, strlen(method), false);
    for (int i = 0; i < nhdrs; i++) {
        b_puts(&b, "\nheader = \"");
        // The name and value are one quoted config value ("Name: value"), escaped as one string.
        for (int part = 0; part < 2; part++) {
            const char *s = part ? hdrs[i].value : hdrs[i].name;
            size_t n = strlen(s);
            for (size_t k = 0; k < n; k++) {
                unsigned char c = (unsigned char)s[k];
                switch (c) {
                case '"': b_puts(&b, "\\\""); break;
                case '\\': b_puts(&b, "\\\\"); break;
                case '\t': b_puts(&b, "\\t"); break;
                case '\v': b_puts(&b, "\\v"); break;
                default: b_putc(&b, (char)c); break;
                }
            }
            if (!part) b_puts(&b, ": ");
        }
        b_putc(&b, '"');
    }
    if (body_len) {
        b_puts(&b, "\ndata-binary = ");
        if (!b_quoted(&b, body, body_len, false)) {
            set_why(why, cap, "the body holds a NUL byte");
            free(b.p);
            return NULL;
        }
    }
    b_puts(&b, "\nproto = \"=https\"\nproto-redir = \"=https\"\nconnect-timeout = \"15\"\nmax-time = \"30\"\ngloboff\nsilent");
    if (limit) b_printf(&b, "\nmax-filesize = \"%llu\"", (unsigned long long)limit);
    b_puts(&b, "\ndump-header = ");
    b_quoted(&b, header_file, strlen(header_file), false);
    b_puts(&b, "\nwrite-out = \"%{stderr}%{http_code}\\n\"\n");
    if (b.oom) {
        set_why(why, cap, "out of memory");
        free(b.p);
        return NULL;
    }
    return b.p;
}

// ------------------------------------------------------------------ Windows: WinHTTP
#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
#include <winhttp.h>

static wchar_t *wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc((size_t)(n > 0 ? n : 1) * sizeof *w);
    if (w) {
        w[0] = 0;
        MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    }
    return w;
}

bool https_request(const char *method, const char *url, const HttpsHeader *hdrs, int nhdrs, const char *body,
                   size_t body_len, size_t limit, HttpsResponse *out, char *why, size_t cap) {
    if (why && cap) why[0] = 0;
    if (out) memset(out, 0, sizeof *out);
    if (!out) {
        set_why(why, cap, "no response");
        log_call(method, url, 0);
        return false;
    }
    if (!valid_method(method) || !valid_url(url) || nhdrs < 0 || (nhdrs && !hdrs) || (body_len && !body) ||
        body_len > 0xffffffffu) {
        set_why(why, cap, "invalid request");
        log_call(method, url, 0);
        return false;
    }

    wchar_t *wurl = wide(url), *wmethod = wide(method);
    URL_COMPONENTS uc = {.dwStructSize = sizeof uc,
                         .dwHostNameLength = (DWORD)-1,
                         .dwUrlPathLength = (DWORD)-1,
                         .dwExtraInfoLength = (DWORD)-1};
    wchar_t host[256], path[4096];
    HINTERNET s = NULL, c = NULL, r = NULL;
    wchar_t *whdrs = NULL;
    int status = 0, retry = 0;
    bool body_ok = false;
    if (!wurl || !wmethod || !WinHttpCrackUrl(wurl, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS ||
        uc.dwHostNameLength >= 256 || uc.dwUrlPathLength + uc.dwExtraInfoLength >= 4096)
        goto out;
    wcsncpy(host, uc.lpszHostName, uc.dwHostNameLength);
    host[uc.dwHostNameLength] = 0;
    wcsncpy(path, uc.lpszUrlPath, uc.dwUrlPathLength + uc.dwExtraInfoLength);
    path[uc.dwUrlPathLength + uc.dwExtraInfoLength] = 0;

    if (nhdrs) {
        size_t n = 1;
        for (int i = 0; i < nhdrs; i++) n += strlen(hdrs[i].name) + strlen(hdrs[i].value) + 4;
        char *h = malloc(n);
        if (!h) goto out;
        h[0] = 0;
        for (int i = 0; i < nhdrs; i++) {
            for (const unsigned char *p = (const unsigned char *)hdrs[i].name; *p; p++)
                if (!token_char(*p)) {
                    free(h);
                    goto out;
                }
            for (const unsigned char *p = (const unsigned char *)hdrs[i].value; *p; p++)
                if (*p == '\r' || *p == '\n' || (*p < 0x20 && *p != '\t') || *p == 0x7f) {
                    free(h);
                    goto out;
                }
            strcat(h, hdrs[i].name);
            strcat(h, ": ");
            strcat(h, hdrs[i].value);
            strcat(h, "\r\n");
        }
        whdrs = wide(h);
        free(h);
        if (!whdrs) goto out;
    }

    // A plain client name: nothing about the player.
    s = WinHttpOpen(L"SuperOdysseyRecomp", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) goto out;
    WinHttpSetTimeouts(s, 15000, 15000, 30000, 30000);
    c = WinHttpConnect(s, host, uc.nPort, 0);
    r = c ? WinHttpOpenRequest(c, wmethod, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                               WINHTTP_FLAG_SECURE)
          : NULL;
    if (!r) goto out;
    {
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW;  // (POSTs are never redirected; no redirect is)
        WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy);
    }
    if (!WinHttpSendRequest(r, whdrs ? whdrs : WINHTTP_NO_ADDITIONAL_HEADERS, whdrs ? (DWORD)-1 : 0,
                            body_len ? (LPVOID)body : WINHTTP_NO_REQUEST_DATA, (DWORD)body_len, 0, 0) ||
        !WinHttpReceiveResponse(r, NULL))
        goto out;
    {
        DWORD code = 0, sz = sizeof code;
        if (!WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL))
            goto out;
        status = (int)code;
    }
    {
        wchar_t ra[128];
        DWORD rasz = sizeof ra;
        if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CUSTOM, L"Retry-After", ra, &rasz, WINHTTP_NO_HEADER_INDEX)) {
            ra[(sizeof ra / sizeof ra[0]) - 1] = 0;
            long v = wcstol(ra, NULL, 10);
            if (v > 0) retry = v > INT_MAX ? INT_MAX : (int)v;
        }
    }
    {
        size_t n = 0, bcap = 4096;
        char *b = malloc(bcap);
        if (!b) goto out;
        for (;;) {
            char chunk[16384];
            DWORD got = 0;
            if (!WinHttpReadData(r, chunk, sizeof chunk, &got)) {
                free(b);
                goto out;
            }
            if (!got) break;
            if (limit && n + got > limit) {
                free(b);
                set_why(why, cap, "the response is larger than %zu bytes", limit);
                goto out;
            }
            if (n + got + 1 > bcap) {
                size_t nc = bcap;
                while (nc < n + got + 1) {
                    if (nc > SIZE_MAX / 2) {
                        free(b);
                        goto out;
                    }
                    nc *= 2;
                }
                char *nb = realloc(b, nc);
                if (!nb) {
                    free(b);
                    goto out;
                }
                b = nb;
                bcap = nc;
            }
            memcpy(b + n, chunk, got);
            n += got;
        }
        b[n] = 0;
        out->body = b;
        out->len = n;
        body_ok = true;
    }

out:
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    free(whdrs);
    free(wurl);
    free(wmethod);
    if (body_ok && status > 0) {
        out->status = status;
        out->retry_after = retry;
    }
    if (!body_ok && status > 0 && (!why || !why[0])) set_why(why, cap, "couldn't read the response");
    if (!body_ok && status <= 0 && (!why || !why[0])) set_why(why, cap, "the request did not reach the server");
    log_call(method, url, status);
    return body_ok && status > 0;
}

void https_response_free(HttpsResponse *r) {
    if (!r) return;
    free(r->body);
    memset(r, 0, sizeof *r);
}

#elif defined(__linux__) || defined(__APPLE__)
// ------------------------------------------------------------------ Linux / macOS: the system's curl
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static bool write_all(int fd, const char *p, size_t n) {
    while (n) {
        ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        p += w;
        n -= (size_t)w;
    }
    return true;
}

static int retry_after_from(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[1024];
    int retry = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncasecmp(p, "Retry-After:", 12) == 0) {
            p += 12;
            while (*p == ' ' || *p == '\t') p++;
            long v = strtol(p, NULL, 10);
            if (v > 0) retry = v > INT_MAX ? INT_MAX : (int)v;
        }
    }
    fclose(f);
    return retry;
}

static int status_from_headers(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[256];
    int status = 0;
    if (fgets(line, sizeof line, f)) {
        char *p = line;
        if (strncasecmp(p, "HTTP/", 5) == 0) {
            p = strchr(p, ' ');
            if (p) status = atoi(p + 1);
        }
    }
    fclose(f);
    return status;
}

bool https_request(const char *method, const char *url, const HttpsHeader *hdrs, int nhdrs, const char *body,
                   size_t body_len, size_t limit, HttpsResponse *out, char *why, size_t cap) {
    if (why && cap) why[0] = 0;
    if (out) memset(out, 0, sizeof *out);
    if (!out) {
        set_why(why, cap, "no response");
        log_call(method, url, 0);
        return false;
    }
    if (!valid_method(method) || !valid_url(url) || nhdrs < 0 || (nhdrs && !hdrs) || (body_len && !body)) {
        set_why(why, cap, "invalid request");
        log_call(method, url, 0);
        return false;
    }

    char cfg_path[] = "/tmp/odyssey-https-config-XXXXXX";
    char hdr_path[] = "/tmp/odyssey-https-headers-XXXXXX";
    int cfd = mkstemp(cfg_path);
    int hfd = mkstemp(hdr_path);
    if (cfd < 0 || hfd < 0) {
        if (cfd >= 0) close(cfd), unlink(cfg_path);
        if (hfd >= 0) close(hfd), unlink(hdr_path);
        set_why(why, cap, "couldn't make a temporary file");
        log_call(method, url, 0);
        return false;
    }
    close(hfd);  // (curl -D opens it again; the path remains until after the read)
    unlink(cfg_path);  // (the fd is enough; nothing can read the config from the disk afterwards)

    char *cfg = https_curl_config(method, url, hdrs, nhdrs, body, body_len, limit, hdr_path, why, cap);
    if (!cfg) {
        close(cfd);
        unlink(hdr_path);
        log_call(method, url, 0);
        return false;
    }
    if (!write_all(cfd, cfg, strlen(cfg)) || lseek(cfd, 0, SEEK_SET) < 0) {
        close(cfd);
        free(cfg);
        unlink(hdr_path);
        set_why(why, cap, "couldn't write the curl config");
        log_call(method, url, 0);
        return false;
    }
    free(cfg);

    int outp[2] = {-1, -1}, errp[2] = {-1, -1};
    if (pipe(outp) || pipe(errp)) {
        if (outp[0] >= 0) close(outp[0]), close(outp[1]);
        close(cfd);
        unlink(hdr_path);
        set_why(why, cap, "couldn't make a pipe");
        log_call(method, url, 0);
        return false;
    }

    const char *argv[] = {"curl", "-s", "--config", "-", NULL};
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, cfd, 0);
    posix_spawn_file_actions_adddup2(&fa, outp[1], 1);
    posix_spawn_file_actions_adddup2(&fa, errp[1], 2);
    // (close only descriptors of our own: one that happens to be 0, 1 or 2 is the child's stdin/stdout/stderr now)
    if (cfd > 2) posix_spawn_file_actions_addclose(&fa, cfd);
    if (outp[0] > 2) posix_spawn_file_actions_addclose(&fa, outp[0]);
    if (outp[1] > 2) posix_spawn_file_actions_addclose(&fa, outp[1]);
    if (errp[0] > 2) posix_spawn_file_actions_addclose(&fa, errp[0]);
    if (errp[1] > 2) posix_spawn_file_actions_addclose(&fa, errp[1]);
    pid_t pid;
    int err = posix_spawnp(&pid, "curl", &fa, NULL, (char *const *)argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (cfd > 2) close(cfd);
    if (outp[1] > 2) close(outp[1]);
    if (errp[1] > 2) close(errp[1]);
    if (err) {
        close(outp[0]);
        close(errp[0]);
        unlink(hdr_path);
        set_why(why, cap, "curl couldn't be started (%s)", strerror(err));
        log_call(method, url, 0);
        return false;
    }

    char *buf = NULL;
    size_t n = 0, bcap = 0;
    bool too_big = false, read_error = false;
    for (;;) {
        char chunk[16384];
        ssize_t r = read(outp[0], chunk, sizeof chunk);
        if (r < 0) {
            if (errno == EINTR) continue;
            read_error = true;
            break;
        }
        if (!r) break;
        if (limit && n + (size_t)r > limit) {
            too_big = true;
            break;
        }
        if (n + (size_t)r + 1 > bcap) {
            size_t nc = bcap ? bcap : 4096;
            while (nc < n + (size_t)r + 1) {
                if (nc > SIZE_MAX / 2) {
                    read_error = true;
                    break;
                }
                nc *= 2;
            }
            if (read_error) break;
            char *nb = realloc(buf, nc);
            if (!nb) {
                read_error = true;
                break;
            }
            buf = nb;
            bcap = nc;
        }
        memcpy(buf + n, chunk, (size_t)r);
        n += (size_t)r;
    }
    close(outp[0]);

    char status_text[256];
    size_t sn = 0;
    while (sn + 1 < sizeof status_text) {
        ssize_t r = read(errp[0], status_text + sn, sizeof status_text - 1 - sn);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (!r) break;
        sn += (size_t)r;
    }
    status_text[sn] = 0;
    close(errp[0]);

    int wst = 0;
    while (waitpid(pid, &wst, 0) < 0 && errno == EINTR) {}
    if (too_big || read_error) {
        if (too_big) set_why(why, cap, "the response is larger than %zu bytes", limit);
        else set_why(why, cap, "couldn't read the response");
        free(buf);
        unlink(hdr_path);
        log_call(method, url, 0);
        return false;
    }

    int status = 0;
    {
        // (the write-out is the last line of stderr; -sS's errors also go there, so take the last run of digits)
        char *p = status_text;
        for (char *q = status_text; *q; q++)
            if (*q == '\n') p = q + 1;
        while (*p && (*p < '0' || *p > '9')) p++;
        status = atoi(p);
    }
    if (!status) status = status_from_headers(hdr_path);
    int retry = retry_after_from(hdr_path);
    unlink(hdr_path);

    if (!(WIFEXITED(wst) && WEXITSTATUS(wst) == 0)) {
        free(buf);
        int code = WIFEXITED(wst) ? WEXITSTATUS(wst) : -1;
        if (code == 63) set_why(why, cap, "the response is larger than %zu bytes", limit);
        else if (code == 28) set_why(why, cap, "the request timed out");
        else if (code > 0) set_why(why, cap, "curl exited with %d", code);
        else set_why(why, cap, "curl was killed");
        log_call(method, url, status);
        return false;
    }

    if (!status) {
        free(buf);
        if (WIFEXITED(wst) && WEXITSTATUS(wst))
            set_why(why, cap, "couldn't reach the server (curl exit %d)", WEXITSTATUS(wst));
        else set_why(why, cap, "couldn't reach the server");
        log_call(method, url, 0);
        return false;
    }

    if (!buf) {
        buf = malloc(1);
        if (!buf) {
            set_why(why, cap, "out of memory");
            log_call(method, url, 0);
            return false;
        }
    }
    buf[n] = 0;
    out->status = status;
    out->body = buf;
    out->len = n;
    out->retry_after = retry;
    log_call(method, url, status);
    return true;
}

void https_response_free(HttpsResponse *r) {
    if (!r) return;
    free(r->body);
    memset(r, 0, sizeof *r);
}

#else
bool https_request(const char *method, const char *url, const HttpsHeader *hdrs, int nhdrs, const char *body,
                   size_t body_len, size_t limit, HttpsResponse *out, char *why, size_t cap) {
    (void)hdrs, (void)nhdrs, (void)body, (void)body_len, (void)limit;
    (void)out, (void)why, (void)cap;
    log_call(method, url, 0);
    return false;
}
void https_response_free(HttpsResponse *r) { (void)r; }
#endif
