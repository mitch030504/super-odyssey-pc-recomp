// The Nextendo id_token (runtime/net/idtoken.c) and the acc service's Nextendo path (runtime/services/acc.c; B4):
// `make test-acc-idtoken`.
//
// Checks: the JWT's header and every claim (iss, aud, typ, sub, jti, di/bs:did, sn, hm, tv, nnex, iat/exp, no app_id),
// a signature verified with the public half of the per-install key, opaque nx2 text round-tripping, a too-small output
// failing; the key file (created 0600, reloaded to the same public key, a corrupt one is a clear error); and the service
// driven directly - availability, the pid, IAsyncContext (event, HasDone, GetResult), LoadIdTokenCache's bytes and size,
// the cache, a new token after the nx2 or tv changes, no provider / provider false / no display version, and Nextendo
// off answering exactly as today. No network and no game files.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#endif

#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>

#include "../runtime/hle.h"
#include "../runtime/ipc.h"
#include "../runtime/net/idtoken.h"
#include "../runtime/services/acc.h"

// ------------------------------------------------------------------ test harness
static int checks, failures;

static void check(int cond, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void check(int cond, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    checks++;
    fprintf(stdout, "%s ", cond ? "PASS" : "FAIL");
    vfprintf(stdout, fmt, ap);
    fputc('\n', stdout);
    if (!cond) failures++;
    va_end(ap);
}

static char g_root[1024];
static bool g_test_nextendo;

// The runtime pieces acc.c asks for that this test does not link (no guest thread, no kernel, no ipc.c).
pthread_mutex_t g_klock = PTHREAD_MUTEX_INITIALIZER;

static KObject *g_handles[256];
static uint32_t g_nhandles;

uint32_t kernel_new_handle(KObject *o) {
    if (g_nhandles == sizeof g_handles / sizeof *g_handles) return 0;
    g_handles[g_nhandles++] = o;
    return g_nhandles;
}

KObject *handle_get(uint32_t h) { return h >= 1 && h <= g_nhandles ? g_handles[h - 1] : NULL; }

KEvent *kernel_create_event_pair(uint32_t *w, uint32_t *r) {
    KObject *ev = calloc(1, sizeof *ev);
    if (!ev) return NULL;
    ev->type = KOBJ_EVENT;
    *w = kernel_new_handle(ev);
    *r = kernel_new_handle(ev);
    return ev;
}

void kernel_signal(KObject *o) { o->signaled = true; }

Service *service_new(const char *name, ServiceHandler h, void *state) {
    Service *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->name = strdup(name);
    s->handler = h;
    s->state = state;
    return s;
}

void ipc_return_object(IpcResp *resp, Service *s) { resp->objects[resp->nobjects++] = s; }

bool settings_online(void) { return true; }
bool settings_nextendo(void) { return g_test_nextendo; }
const char *settings_player_name(void) { return "Link"; }
const char *rt_data_root(void) { return g_root; }

// ------------------------------------------------------------------ files and folders
static bool make_dir(const char *path) {
#ifdef _WIN32
    return _mkdir(path) == 0 || errno == EEXIST;
#else
    return mkdir(path, 0700) == 0 || errno == EEXIST;
#endif
}

static bool make_root(void) {
#ifndef _WIN32
    char tmpl[] = "/tmp/acc-idtoken-XXXXXX";
    if (!mkdtemp(tmpl)) return false;
    snprintf(g_root, sizeof g_root, "%s", tmpl);
    return true;
#else
    const char *tmp = getenv("TEMP");
    if (!tmp || !*tmp) tmp = ".";
    snprintf(g_root, sizeof g_root, "%s\\acc-idtoken-%u", tmp, (unsigned)time(NULL));
    return make_dir(g_root);
#endif
}

static bool write_file(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, n, f) == n;
    if (fclose(f) != 0) ok = false;
    return ok;
}

// ------------------------------------------------------------------ one IPC request
typedef struct {
    uint8_t raw[0x100];
    uint8_t data[0x200];
    IpcReq req;
    IpcResp resp;
} Call;

static void call_init(Call *c, uint32_t cmd) {
    memset(c, 0, sizeof *c);
    c->req.cmd = cmd;
    c->req.data = c->raw;
}

static void buf(Call *c, void *mem, uint64_t size, bool is_out) {
    if (is_out) {
        IpcBuf *b = &c->req.b[c->req.nb++];
        b->addr = (uint64_t)(uintptr_t)mem;
        b->size = size;
    } else {
        IpcBuf *a = &c->req.a[c->req.na++];
        a->addr = (uint64_t)(uintptr_t)mem;
        a->size = size;
    }
}

static void call_run(Call *c, Service *s) {
    memset(&c->resp, 0, sizeof c->resp);
    s->handler(s, &c->req, &c->resp);
    memcpy(c->data, c->resp.data, c->resp.data_size < sizeof c->data ? c->resp.data_size : sizeof c->data);
}

static uint32_t out_u32(Call *c, int off) {
    uint32_t v;
    memcpy(&v, c->data + off, 4);
    return v;
}

static uint64_t out_u64(Call *c, int off) {
    uint64_t v;
    memcpy(&v, c->data + off, 8);
    return v;
}

static Service *make_manager(void) {
    Service root = {.name = "acc:u0", .handler = acc_test_u0};
    Call c;
    call_init(&c, 101);
    call_run(&c, &root);
    if (c.resp.result != 0 || c.resp.nobjects != 1) return NULL;
    return c.resp.objects[0];
}

// ------------------------------------------------------------------ base64url / JWT parsing
static unsigned char *b64url_decode(const char *in, size_t n, size_t *out_len) {
    char *tmp = malloc(n + 4);
    if (!tmp) return NULL;
    size_t len = 0;
    for (size_t i = 0; i < n; i++) {
        char c = in[i];
        if (c == '-') c = '+';
        else if (c == '_') c = '/';
        tmp[len++] = c;
    }
    while (len % 4) tmp[len++] = '=';
    size_t need = 0;
    int ret = mbedtls_base64_decode(NULL, 0, &need, (const unsigned char *)tmp, len);
    if (ret != MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL && ret != 0) {
        free(tmp);
        return NULL;
    }
    unsigned char *out = malloc(need ? need : 1);
    if (!out) {
        free(tmp);
        return NULL;
    }
    ret = mbedtls_base64_decode(out, need, &need, (const unsigned char *)tmp, len);
    free(tmp);
    if (ret != 0) {
        free(out);
        return NULL;
    }
    *out_len = need;
    return out;
}

static char *dup_n(const char *s, size_t n) {
    char *p = malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}

static bool split_jwt(const char *jwt, size_t len, char **h, size_t *hl, char **p, size_t *pl, char **s,
                      size_t *sl) {
    const char *d1 = memchr(jwt, '.', len);
    if (!d1) return false;
    const char *d2 = memchr(d1 + 1, '.', (size_t)(jwt + len - (d1 + 1)));
    if (!d2) return false;
    if (memchr(d2 + 1, '.', (size_t)(jwt + len - (d2 + 1)))) return false;
    *hl = (size_t)(d1 - jwt);
    *pl = (size_t)(d2 - (d1 + 1));
    *sl = (size_t)(jwt + len - (d2 + 1));
    *h = dup_n(jwt, *hl);
    *p = dup_n(d1 + 1, *pl);
    *s = dup_n(d2 + 1, *sl);
    return *h && *p && *s;
}

typedef struct {
    char iss[128], aud[64], typ[32], sub[64], jti[64], di[64], bsdid[64], sn[64], tv[128], nnex[8192];
    bool hm;
    long long iat, exp;
    bool has_app_id;
    int nfields;
    char order[16][32];
} Claims;

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool json_string(const char **pp, const char *end, char *out, size_t cap, size_t *out_len) {
    const char *p = *pp;
    if (p >= end || *p != '"') return false;
    p++;
    size_t n = 0;
    while (p < end && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        if (c == '\\') {
            if (p >= end) return false;
            char e = *p++;
            switch (e) {
            case '"': c = '"'; break;
            case '\\': c = '\\'; break;
            case '/': c = '/'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'u': {
                if (end - p < 4) return false;
                int h0 = hexval(p[0]), h1 = hexval(p[1]), h2 = hexval(p[2]), h3 = hexval(p[3]);
                if (h0 < 0 || h1 < 0 || h2 < 0 || h3 < 0) return false;
                unsigned cp = (unsigned)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                p += 4;
                if (cp < 0x80) {
                    if (n + 1 >= cap) return false;
                    out[n++] = (char)cp;
                } else if (cp < 0x800) {
                    if (n + 2 >= cap) return false;
                    out[n++] = (char)(0xc0 | (cp >> 6));
                    out[n++] = (char)(0x80 | (cp & 0x3f));
                } else {
                    if (n + 3 >= cap) return false;
                    out[n++] = (char)(0xe0 | (cp >> 12));
                    out[n++] = (char)(0x80 | ((cp >> 6) & 0x3f));
                    out[n++] = (char)(0x80 | (cp & 0x3f));
                }
                continue;
            }
            default: return false;
            }
        }
        if (n + 1 >= cap) return false;
        out[n++] = (char)c;
    }
    if (p >= end || *p != '"') return false;
    p++;
    out[n] = 0;
    *out_len = n;
    *pp = p;
    return true;
}

static void skip_ws(const char **pp, const char *end) {
    while (*pp < end && (**pp == ' ' || **pp == '\t' || **pp == '\r' || **pp == '\n')) (*pp)++;
}

static bool parse_claims(const char *json, size_t len, Claims *c) {
    memset(c, 0, sizeof *c);
    const char *p = json, *end = json + len;
    skip_ws(&p, end);
    if (p >= end || *p != '{') return false;
    p++;
    for (;;) {
        skip_ws(&p, end);
        if (p < end && *p == '}') {
            p++;
            break;
        }
        char key[64];
        size_t key_len = 0;
        if (!json_string(&p, end, key, sizeof key, &key_len)) return false;
        skip_ws(&p, end);
        if (p >= end || *p != ':') return false;
        p++;
        skip_ws(&p, end);
        char val[8192];
        size_t val_len = 0;
        bool is_string = false;
        if (p < end && *p == '"') {
            is_string = true;
            if (!json_string(&p, end, val, sizeof val, &val_len)) return false;
        } else if (end - p >= 4 && !memcmp(p, "true", 4)) {
            memcpy(val, "true", 5);
            p += 4;
        } else if (end - p >= 5 && !memcmp(p, "false", 5)) {
            memcpy(val, "false", 6);
            p += 5;
        } else if (p < end && (*p == '-' || (*p >= '0' && *p <= '9'))) {
            const char *start = p;
            while (p < end && ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+')) p++;
            size_t n = (size_t)(p - start);
            if (n >= sizeof val) return false;
            memcpy(val, start, n);
            val[n] = 0;
        } else {
            return false;
        }
        if (c->nfields < (int)(sizeof c->order / sizeof *c->order)) {
            snprintf(c->order[c->nfields], sizeof c->order[0], "%s", key);
        }
        c->nfields++;
        if (!strcmp(key, "iss")) snprintf(c->iss, sizeof c->iss, "%s", val);
        else if (!strcmp(key, "aud")) snprintf(c->aud, sizeof c->aud, "%s", val);
        else if (!strcmp(key, "typ")) snprintf(c->typ, sizeof c->typ, "%s", val);
        else if (!strcmp(key, "sub")) snprintf(c->sub, sizeof c->sub, "%s", val);
        else if (!strcmp(key, "jti")) snprintf(c->jti, sizeof c->jti, "%s", val);
        else if (!strcmp(key, "di")) snprintf(c->di, sizeof c->di, "%s", val);
        else if (!strcmp(key, "bs:did")) snprintf(c->bsdid, sizeof c->bsdid, "%s", val);
        else if (!strcmp(key, "sn")) snprintf(c->sn, sizeof c->sn, "%s", val);
        else if (!strcmp(key, "hm")) c->hm = !strcmp(val, "true");
        else if (!strcmp(key, "tv")) snprintf(c->tv, sizeof c->tv, "%s", val);
        else if (!strcmp(key, "nnex")) {
            if (val_len >= sizeof c->nnex) return false;
            memcpy(c->nnex, val, val_len + 1);
        } else if (!strcmp(key, "iat")) c->iat = strtoll(val, NULL, 10);
        else if (!strcmp(key, "exp")) c->exp = strtoll(val, NULL, 10);
        else if (!strcmp(key, "app_id")) c->has_app_id = true;
        (void)is_string;
        skip_ws(&p, end);
        if (p < end && *p == ',') {
            p++;
            continue;
        }
        if (p < end && *p == '}') {
            p++;
            break;
        }
        return false;
    }
    skip_ws(&p, end);
    return p == end;
}

static bool token_payload(const char *jwt, size_t len, Claims *c) {
    size_t hl = 0, pl = 0, sl = 0;
    char *h = NULL, *p = NULL, *s = NULL;
    unsigned char *pd = NULL;
    size_t pdn = 0;
    bool ok = false;
    if (!split_jwt(jwt, len, &h, &hl, &p, &pl, &s, &sl)) goto out;
    (void)hl;
    (void)sl;
    pd = b64url_decode(p, pl, &pdn);
    if (!pd) goto out;
    ok = parse_claims((const char *)pd, pdn, c);
out:
    free(h);
    free(p);
    free(s);
    free(pd);
    return ok;
}

static bool is_hex_lower(const char *s, size_t n) {
    if (strlen(s) != n) return false;
    for (size_t i = 0; i < n; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return true;
}

static bool is_uuid4(const char *s) {
    if (strlen(s) != 36) return false;
    for (int i = 0; i < 36; i++) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (s[i] != '-') return false;
        } else if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) {
            return false;
        }
    }
    return s[14] == '4' && (s[19] == '8' || s[19] == '9' || s[19] == 'a' || s[19] == 'b');
}

static bool load_public_key(const char *key_path, mbedtls_pk_context *pub) {
    mbedtls_pk_context priv;
    mbedtls_pk_init(&priv);
    unsigned char *buf = NULL;
    bool ok = false;
    FILE *f = fopen(key_path, "rb");
    if (!f) goto out;
    if (fseek(f, 0, SEEK_END) != 0) goto out;
    long size = ftell(f);
    if (size <= 0 || fseek(f, 0, SEEK_SET) != 0) goto out;
    buf = malloc((size_t)size + 1);
    if (!buf) goto out;
    if (fread(buf, 1, (size_t)size, f) != (size_t)size) goto out;
    buf[size] = 0;
    if (mbedtls_pk_parse_key(&priv, buf, (size_t)size + 1, NULL, 0, NULL, NULL) != 0) goto out;
    unsigned char pem[4096];
    if (mbedtls_pk_write_pubkey_pem(&priv, pem, sizeof pem) != 0) goto out;
    if (mbedtls_pk_parse_public_key(pub, pem, strlen((char *)pem) + 1) != 0) goto out;
    ok = true;
out:
    free(buf);
    if (f) fclose(f);
    mbedtls_pk_free(&priv);
    return ok;
}

// Check a token's structure, claims and RS256 signature. Returns true when every check passed.
static bool check_token(const char *what, const char *jwt, size_t len, const char *nx2, const char *tv,
                        mbedtls_pk_context *pub) {
    bool ok = true;
    size_t hl = 0, pl = 0, sl = 0;
    char *h = NULL, *p = NULL, *s = NULL;
    unsigned char *hd = NULL, *pd = NULL, *sd = NULL;
    size_t hdn = 0, pdn = 0, sdn = 0;
    Claims c;

    if (!split_jwt(jwt, len, &h, &hl, &p, &pl, &s, &sl)) {
        check(0, "%s: the token has exactly two dots", what);
        return false;
    }
    hd = b64url_decode(h, hl, &hdn);
    pd = b64url_decode(p, pl, &pdn);
    sd = b64url_decode(s, sl, &sdn);
    if (!hd || !pd || !sd) {
        check(0, "%s: all three parts base64url-decode", what);
        ok = false;
        goto out;
    }

    static const char header[] = "{\"alg\":\"RS256\",\"typ\":\"JWT\"}";
    check(hdn == sizeof header - 1 && !memcmp(hd, header, sizeof header - 1), "%s: the header is exactly the RS256 JWT one",
          what);
    ok &= hdn == sizeof header - 1 && !memcmp(hd, header, sizeof header - 1);

    {
        unsigned char *signed_data = malloc(hl + 1 + pl);
        unsigned char hash[32];
        bool good = signed_data != NULL;
        if (signed_data) {
            memcpy(signed_data, h, hl);
            signed_data[hl] = '.';
            memcpy(signed_data + hl + 1, p, pl);
            good = mbedtls_sha256(signed_data, hl + 1 + pl, hash, 0) == 0;
        }
        int vr = good ? mbedtls_pk_verify(pub, MBEDTLS_MD_SHA256, hash, sizeof hash, sd, sdn) : -1;
        check(vr == 0, "%s: the RS256 signature verifies with the public key", what);
        ok &= vr == 0;
        free(signed_data);
    }

    if (!parse_claims((const char *)pd, pdn, &c)) {
        check(0, "%s: the claims are a JSON object this test can read", what);
        ok = false;
        goto out;
    }

    static const char *const expected[] = {"iss", "aud", "typ", "sub", "jti", "di", "bs:did", "sn", "hm", "tv", "nnex",
                                           "iat", "exp"};
    bool order = c.nfields == (int)(sizeof expected / sizeof *expected);
    for (size_t i = 0; order && i < sizeof expected / sizeof *expected; i++) order = !strcmp(c.order[i], expected[i]);
    check(order, "%s: the claims are exactly in the reference's order (no app_id)", what);
    ok &= order;

    check(!strcmp(c.iss, "https://e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com"), "%s: iss", what);
    check(!strcmp(c.aud, "ed9e2f05d286f7b8"), "%s: aud", what);
    check(!strcmp(c.typ, "id_token"), "%s: typ", what);
    check(is_hex_lower(c.sub, 32), "%s: sub is 32 lowercase hex digits", what);
    check(is_uuid4(c.jti), "%s: jti is a UUID v4 (%s)", what, c.jti);
    check(is_hex_lower(c.di, 32) && !strcmp(c.di, c.bsdid), "%s: di == bs:did (32 lowercase hex digits)", what);
    check(!strcmp(c.sn, "XAW10000000000"), "%s: sn", what);
    check(c.hm, "%s: hm is true", what);
    check(!strcmp(c.tv, tv), "%s: tv is \"%s\" (%s)", what, tv, c.tv);
    check(!c.has_app_id, "%s: no app_id", what);
    check(c.exp - c.iat == 10800, "%s: exp - iat = 10800 (%lld)", what, c.exp - c.iat);
    check(!strcmp(c.nnex, nx2), "%s: nnex round-trips the nx2 token byte for byte", what);
    ok &= !strcmp(c.iss, "https://e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com") &&
          !strcmp(c.aud, "ed9e2f05d286f7b8") && !strcmp(c.typ, "id_token") && is_hex_lower(c.sub, 32) &&
          is_uuid4(c.jti) && is_hex_lower(c.di, 32) && !strcmp(c.di, c.bsdid) && !strcmp(c.sn, "XAW10000000000") &&
          c.hm && !strcmp(c.tv, tv) && !c.has_app_id && c.exp - c.iat == 10800 && !strcmp(c.nnex, nx2);

out:
    free(h);
    free(p);
    free(s);
    free(hd);
    free(pd);
    free(sd);
    return ok;
}

// ------------------------------------------------------------------ key and ids files
static void test_key_files(void) {
    char dir[1200], key_path[1300], bad_path[1300], ids_path[1300];
    snprintf(dir, sizeof dir, "%s/keytest", g_root);
    check(make_dir(dir), "key: temp folder %s", dir);
    snprintf(key_path, sizeof key_path, "%s/idtoken-key.pem", dir);
    snprintf(bad_path, sizeof bad_path, "%s/corrupt.pem", dir);
    snprintf(ids_path, sizeof ids_path, "%s/idtoken-ids.bin", dir);

    char why[256] = {0};
    mbedtls_pk_context a;
    mbedtls_pk_init(&a);
    check(idtoken_key_load_or_create(key_path, &a, why, sizeof why), "key: created (%s)", why[0] ? why : "ok");
    check(mbedtls_pk_can_do(&a, MBEDTLS_PK_RSA) && mbedtls_pk_get_bitlen(&a) == 2048,
          "key: RSA 2048 (%zu bits)", mbedtls_pk_get_bitlen(&a));
#ifndef _WIN32
    struct stat st;
    check(stat(key_path, &st) == 0 && (st.st_mode & 0777) == 0600, "key: created with mode 0600 (%04o)",
          stat(key_path, &st) == 0 ? (unsigned)(st.st_mode & 0777) : 0);
#endif

    mbedtls_pk_context b;
    mbedtls_pk_init(&b);
    why[0] = 0;
    check(idtoken_key_load_or_create(key_path, &b, why, sizeof why), "key: reloaded (%s)", why[0] ? why : "ok");
    unsigned char pa[4096], pb[4096];
    int ra = mbedtls_pk_write_pubkey_pem(&a, pa, sizeof pa);
    int rb = mbedtls_pk_write_pubkey_pem(&b, pb, sizeof pb);
    check(ra == 0 && rb == 0 && !strcmp((char *)pa, (char *)pb), "key: the reload has the same public key");

    check(write_file(bad_path, "this is not a key\n", 18), "key: wrote a corrupt file");
    mbedtls_pk_context c;
    mbedtls_pk_init(&c);
    why[0] = 0;
    bool loaded = idtoken_key_load_or_create(bad_path, &c, why, sizeof why);
    check(!loaded && why[0] != 0, "key: a corrupt file is refused with a reason (\"%s\")", why);
    mbedtls_pk_free(&c);

    uint8_t s1[16], d1[16], s2[16], d2[16];
    why[0] = 0;
    check(idtoken_ids_load_or_create(ids_path, s1, d1, why, sizeof why), "ids: created (%s)", why[0] ? why : "ok");
#ifndef _WIN32
    check(stat(ids_path, &st) == 0 && (st.st_mode & 0777) == 0600, "ids: created with mode 0600 (%04o)",
          stat(ids_path, &st) == 0 ? (unsigned)(st.st_mode & 0777) : 0);
#endif
    check(idtoken_ids_load_or_create(ids_path, s2, d2, why, sizeof why) && !memcmp(s1, s2, 16) && !memcmp(d1, d2, 16),
          "ids: reloaded unchanged");

    mbedtls_pk_free(&a);
    mbedtls_pk_free(&b);
}

// ------------------------------------------------------------------ idtoken_build
static void test_build(void) {
    char key_path[1300], why[256] = {0};
    snprintf(key_path, sizeof key_path, "%s/build-key.pem", g_root);
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    check(idtoken_key_load_or_create(key_path, &key, why, sizeof why), "build: key (%s)", why[0] ? why : "ok");

    mbedtls_pk_context pub;
    mbedtls_pk_init(&pub);
    check(load_public_key(key_path, &pub), "build: public key derived from the file");

    char nx2[] = "nx2-\"quote\"-\\slash-\x01-control";
    IdTokenInput in;
    memset(&in, 0, sizeof in);
    in.nx2 = nx2;
    in.tv = "1.4.1";
    in.iat = 1700000000;
    for (int i = 0; i < 16; i++) {
        in.sub[i] = (uint8_t)i;
        in.di[i] = (uint8_t)(0xa0 + i);
    }

    char out[16384];
    size_t len = 0;
    why[0] = 0;
    check(idtoken_build(&in, &key, out, sizeof out, &len, why, sizeof why), "build: a token (%s)",
          why[0] ? why : "ok");
    check(len > 0 && len < sizeof out && out[len] == 0, "build: len %zu and a terminator", len);
    check_token("build", out, len, nx2, "1.4.1", &pub);

    char sub_hex[33], di_hex[33];
    for (int i = 0; i < 16; i++) {
        snprintf(sub_hex + 2 * i, 3, "%02x", in.sub[i]);
        snprintf(di_hex + 2 * i, 3, "%02x", in.di[i]);
    }
    Claims claims;
    check(token_payload(out, len, &claims) && !strcmp(claims.sub, sub_hex) && !strcmp(claims.di, di_hex) &&
              !strcmp(claims.bsdid, di_hex),
          "build: sub/di are this install's 32 hex digits");

    char small[16];
    size_t need = 0;
    why[0] = 0;
    check(!idtoken_build(&in, &key, small, sizeof small, &need, why, sizeof why) && need > sizeof small && why[0],
          "build: a too-small output fails and reports %zu bytes needed", need);

    in.nx2 = NULL;
    why[0] = 0;
    check(!idtoken_build(&in, &key, out, sizeof out, &len, why, sizeof why), "build: no nx2 -> no token (\"%s\")", why);
    in.nx2 = nx2;
    in.tv = NULL;
    why[0] = 0;
    check(!idtoken_build(&in, &key, out, sizeof out, &len, why, sizeof why),
          "build: no display version -> no token (\"%s\")", why);

    mbedtls_pk_free(&pub);
    mbedtls_pk_free(&key);
}

// ------------------------------------------------------------------ the service
static char g_nx2[512] = "nx2-first";
static uint64_t g_pid = 0x1122334455667788ull;
static bool g_provider_ok = true;

static bool test_provider(char *nx2, size_t cap, uint64_t *pid) {
    if (!g_provider_ok) return false;
    snprintf(nx2, cap, "%s", g_nx2);
    *pid = g_pid;
    return true;
}

static bool load_from_manager(Call *c, Service *mgr, uint8_t *out, size_t cap, uint32_t *size) {
    call_init(c, 3);
    buf(c, out, cap, true);
    call_run(c, mgr);
    if (c->resp.result != 0 || c->resp.data_size != 4) return false;
    *size = out_u32(c, 0);
    return true;
}

static void test_service(void) {
    char extracted[1300], nacp[1400], key_path[1300];
    snprintf(extracted, sizeof extracted, "%s/extracted", g_root);
    check(make_dir(extracted), "service: extracted folder");
    snprintf(nacp, sizeof nacp, "%s/control.nacp", extracted);
    snprintf(key_path, sizeof key_path, "%s/nextendo/idtoken-key.pem", g_root);

    // control.nacp: a 0x10-byte display version at 0x3060
    {
        size_t n = 0x3070;
        unsigned char *data = calloc(1, n);
        check(data != NULL, "service: control.nacp buffer");
        if (data) {
            memcpy(data + 0x3060, "1.3.0", 5);
            check(write_file(nacp, data, n), "service: wrote control.nacp");
            free(data);
        }
    }
    unsetenv("ODYSSEY_GAME_DISPLAY_VERSION");
    check(acc_game_display_version() != NULL && !strcmp(acc_game_display_version(), "1.3.0"),
          "service: tv comes from control.nacp (\"%s\")", acc_game_display_version() ? acc_game_display_version() : "NULL");

    setenv("ODYSSEY_GAME_DISPLAY_VERSION", "1.4.1", 1);
    g_test_nextendo = true;
    g_provider_ok = true;
    snprintf(g_nx2, sizeof g_nx2, "%s", "nx2-first");
    acc_set_token_provider(test_provider);

    Service *mgr = make_manager();
    check(mgr != NULL && !strcmp(mgr->name, "IManagerForApplication"), "service: acc:u0 101 -> IManagerForApplication");
    if (!mgr) return;

    Call c;
    call_init(&c, 0);
    call_run(&c, mgr);
    check(c.resp.result == 0 && c.resp.data_size == 0 && c.resp.nobjects == 0,
          "service: CheckAvailability ok");

    call_init(&c, 1);
    call_run(&c, mgr);
    check(c.resp.result == 0 && c.resp.data_size == 8 && out_u64(&c, 0) == g_pid,
          "service: GetAccountId is the provider's pid (%llx)", (unsigned long long)out_u64(&c, 0));

    call_init(&c, 2);
    call_run(&c, mgr);
    check(c.resp.result == 0 && c.resp.nobjects == 1 && !strcmp(c.resp.objects[0]->name, "IAsyncContext"),
          "service: EnsureIdTokenCacheAsync -> IAsyncContext");
    Service *ctx = c.resp.nobjects == 1 ? c.resp.objects[0] : NULL;
    if (!ctx) return;

    call_init(&c, 0);
    call_run(&c, ctx);
    KObject *ev = c.resp.ncopy == 1 ? handle_get(c.resp.copy_handles[0]) : NULL;
    check(c.resp.result == 0 && c.resp.ncopy == 1 && ev && ev->type == KOBJ_EVENT && ev->signaled,
          "service: GetSystemEvent -> a readable event, already signalled");

    call_init(&c, 2);
    call_run(&c, ctx);
    check(c.resp.result == 0 && c.resp.data_size == 1 && c.data[0] == 1, "service: HasDone -> 1");

    call_init(&c, 3);
    call_run(&c, ctx);
    check(c.resp.result == 0, "service: GetResult -> success");

    uint8_t tok1[16384];
    uint32_t size1 = 0;
    check(load_from_manager(&c, mgr, tok1, sizeof tok1, &size1), "service: LoadIdTokenCache (first)");
    check(size1 > 0 && size1 <= sizeof tok1, "service: LoadIdTokenCache size %u", size1);

    mbedtls_pk_context pub;
    mbedtls_pk_init(&pub);
    check(load_public_key(key_path, &pub), "service: the install's public key loads");
    check_token("service token 1", (char *)tok1, size1, g_nx2, "1.4.1", &pub);

    uint8_t tok2[16384];
    uint32_t size2 = 0;
    check(load_from_manager(&c, mgr, tok2, sizeof tok2, &size2), "service: LoadIdTokenCache (again)");
    check(size2 == size1 && !memcmp(tok1, tok2, size1), "service: the same token comes back from the cache");

    snprintf(g_nx2, sizeof g_nx2, "%s", "nx2-second");
    uint8_t tok3[16384];
    uint32_t size3 = 0;
    check(load_from_manager(&c, mgr, tok3, sizeof tok3, &size3), "service: LoadIdTokenCache after the nx2 changed");
    check(size3 != size1 || memcmp(tok1, tok3, size1 < size3 ? size1 : size3) != 0,
          "service: a new token after the provider's nx2 changes");
    check_token("service token 2", (char *)tok3, size3, g_nx2, "1.4.1", &pub);

    uint8_t tok4[16384];
    uint32_t size4 = 0;
    check(load_from_manager(&c, mgr, tok4, sizeof tok4, &size4) && size4 == size3 && !memcmp(tok3, tok4, size3),
          "service: the changed nx2's token is cached too");

    setenv("ODYSSEY_GAME_DISPLAY_VERSION", "1.4.2", 1);
    uint8_t tok5[16384];
    uint32_t size5 = 0;
    check(load_from_manager(&c, mgr, tok5, sizeof tok5, &size5), "service: LoadIdTokenCache after tv changed");
    check_token("service token 3", (char *)tok5, size5, g_nx2, "1.4.2", &pub);
    setenv("ODYSSEY_GAME_DISPLAY_VERSION", "1.4.1", 1);

    // A too-small output buffer: the service fails and never truncates.
    {
        uint8_t tiny[8];
        memset(tiny, 0xA5, sizeof tiny);
        call_init(&c, 3);
        buf(&c, tiny, sizeof tiny, true);
        call_run(&c, mgr);
        bool untouched = true;
        for (size_t i = 0; i < sizeof tiny; i++) untouched &= tiny[i] == 0xA5;
        check(c.resp.result == ACC_NO_ID_TOKEN && untouched, "service: a too-small buffer fails, nothing written");
    }

    mbedtls_pk_free(&pub);

    // No provider: every command is exactly today's.
    acc_set_token_provider(NULL);
    call_init(&c, 1);
    call_run(&c, mgr);
    check(c.resp.result == 0 && c.resp.data_size == 8 && out_u64(&c, 0) == 0x1234567890abcdefull,
          "service: no provider -> today's GetAccountId");
    call_init(&c, 2);
    call_run(&c, mgr);
    check(c.resp.result == 0 && c.resp.data_size == 0x10 && c.resp.nobjects == 0,
          "service: no provider -> today's EnsureIdTokenCacheAsync answer");
    uint8_t untouched_buf[64];
    memset(untouched_buf, 0xA5, sizeof untouched_buf);
    call_init(&c, 3);
    buf(&c, untouched_buf, sizeof untouched_buf, true);
    call_run(&c, mgr);
    bool untouched = true;
    for (size_t i = 0; i < sizeof untouched_buf; i++) untouched &= untouched_buf[i] == 0xA5;
    check(c.resp.result == 0 && c.resp.data_size == 0x10 && untouched, "service: no provider -> today's LoadIdTokenCache");

    // Provider present but without a token: same as no provider.
    acc_set_token_provider(test_provider);
    g_provider_ok = false;
    call_init(&c, 1);
    call_run(&c, mgr);
    check(c.resp.result == 0 && out_u64(&c, 0) == 0x1234567890abcdefull, "service: provider false -> today's GetAccountId");
    call_init(&c, 3);
    buf(&c, untouched_buf, sizeof untouched_buf, true);
    call_run(&c, mgr);
    untouched = true;
    for (size_t i = 0; i < sizeof untouched_buf; i++) untouched &= untouched_buf[i] == 0xA5;
    check(c.resp.result == 0 && c.resp.data_size == 0x10 && untouched, "service: provider false -> no token");

    // A token is available but the display version is unknown: pid is still known, the token fails.
    g_provider_ok = true;
    unsetenv("ODYSSEY_GAME_DISPLAY_VERSION");
    remove(nacp);
    check(acc_game_display_version() == NULL, "service: no control.nacp and no env -> no display version");
    call_init(&c, 1);
    call_run(&c, mgr);
    check(c.resp.result == 0 && out_u64(&c, 0) == g_pid, "service: unknown tv still answers the pid");
    call_init(&c, 2);
    call_run(&c, mgr);
    Service *ctx2 = c.resp.nobjects == 1 ? c.resp.objects[0] : NULL;
    check(c.resp.result == 0 && ctx2 != NULL, "service: unknown tv -> an IAsyncContext");
    if (ctx2) {
        call_init(&c, 3);
        call_run(&c, ctx2);
        check(c.resp.result == ACC_NO_ID_TOKEN, "service: unknown tv -> GetResult is the failure result");
    }
    memset(untouched_buf, 0xA5, sizeof untouched_buf);
    call_init(&c, 3);
    buf(&c, untouched_buf, sizeof untouched_buf, true);
    call_run(&c, mgr);
    untouched = true;
    for (size_t i = 0; i < sizeof untouched_buf; i++) untouched &= untouched_buf[i] == 0xA5;
    check(c.resp.result == ACC_NO_ID_TOKEN && untouched, "service: unknown tv -> LoadIdTokenCache fails, no token");

    // Nextendo off: exactly today's answers, even with a provider that has a token and a known version.
    setenv("ODYSSEY_GAME_DISPLAY_VERSION", "1.4.1", 1);
    g_test_nextendo = false;
    call_init(&c, 1);
    call_run(&c, mgr);
    check(c.resp.result == 0 && c.resp.data_size == 8 && out_u64(&c, 0) == 0x1234567890abcdefull,
          "service: Nextendo off -> today's GetAccountId");
    call_init(&c, 2);
    call_run(&c, mgr);
    check(c.resp.result == 0 && c.resp.data_size == 0x10 && c.resp.nobjects == 0,
          "service: Nextendo off -> today's EnsureIdTokenCacheAsync answer");
    memset(untouched_buf, 0xA5, sizeof untouched_buf);
    call_init(&c, 3);
    buf(&c, untouched_buf, sizeof untouched_buf, true);
    call_run(&c, mgr);
    untouched = true;
    for (size_t i = 0; i < sizeof untouched_buf; i++) untouched &= untouched_buf[i] == 0xA5;
    check(c.resp.result == 0 && c.resp.data_size == 0x10 && untouched, "service: Nextendo off -> today's LoadIdTokenCache");

    // And a control.nacp version is used once the env override is gone (the real path).
    g_test_nextendo = true;
    unsetenv("ODYSSEY_GAME_DISPLAY_VERSION");
    {
        size_t n = 0x3070;
        unsigned char *data = calloc(1, n);
        if (data) {
            memcpy(data + 0x3060, "1.3.0", 5);
            write_file(nacp, data, n);
            free(data);
        }
    }
    snprintf(g_nx2, sizeof g_nx2, "%s", "nx2-nacp");
    uint8_t tok6[16384];
    uint32_t size6 = 0;
    mbedtls_pk_context pub6;
    mbedtls_pk_init(&pub6);
    check(load_from_manager(&c, mgr, tok6, sizeof tok6, &size6), "service: LoadIdTokenCache with control.nacp");
    check(load_public_key(key_path, &pub6), "service: public key for the control.nacp token");
    check_token("service token 4", (char *)tok6, size6, g_nx2, "1.3.0", &pub6);
    mbedtls_pk_free(&pub6);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!make_root()) {
        fprintf(stderr, "FAIL: no temporary folder\n");
        return 1;
    }
    test_key_files();
    test_build();
    test_service();
    fprintf(stdout, "\n%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
