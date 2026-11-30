// The ssl service in its Nextendo mode (runtime/services/ssl.c with settings_nextendo() on): ISslService, ISslContext
// and ISslConnection driven directly, as tests/ssl_trace_test.c does, with a real TLS server on 127.0.0.1 and the guest's
// own socket made by bsd.c's Socket / Connect handlers (`make test-ssl-service`).
//
// What it checks:
//   1. with Nextendo off, the service is exactly runtime/ipc.c's generic stub (in a forked child: ssl.c reads its
//      settings once per process, and this process is about to turn Nextendo on);
//   2. ODYSSEY_ONLINE=1 ODYSSEY_NEXTENDO=1 turns it on (settings_nextendo, the shared setting);
//   3. a blocking handshake against a test CA succeeds, the server saw the SNI name and negotiated ALPN http/1.1, and
//      Write / Read echo through the TLS connection;
//   4. a non-blocking handshake answers IoWouldBlock, Poll says Read, and DoHandshake then completes; Write / Read too;
//   5. a host name the server certificate does not have is InvalidCertDomain (301), and GetVerifyCertError says so;
//   6. a certificate from another CA is UnknownCa (308);
//   7. no host name is NoConnection (208).
//
// The trust store is the one test seam: ssl_test_set_trust (compiled in always, tests only) replaces the process's
// store with this test's CA, so the handshake proves the ssl service really verifies against the store it is given
// (data/nextendo is never read here). The guest fd is a real bsd.c socket, connected through bsd.c's own Socket /
// Connect commands, so bsd_host_socket_take / bsd_host_socket_put are the path under test too.
//
// No game files and no outside network: the server is made at run time with the vendored mbedTLS, as in tests/tls_test.c.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/pem.h>
#include <mbedtls/pk.h>
#include <mbedtls/psa_util.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include "../runtime/hle.h"
#include "../runtime/input_bind.h"
#include "../runtime/ipc.h"
#include "../runtime/net/tls.h"
#include "../runtime/settings.h"

// The ssl service's handler and test hook (runtime/services/ssl.c).
void test_ssl(Service *s, IpcReq *req, IpcResp *resp);
void ssl_test_set_trust(TlsTrust *t);  // (documented in ssl.c as tests only)

// bsd.c's handler (runtime/services/bsd.c): the guest's real sockets.
void test_bsd_u(Service *s, IpcReq *req, IpcResp *resp);

// ------------------------------------------------------------------ the runtime pieces this test links
// No guest thread runs: the core gate is a no-op, and nothing here reboots. ipc.c's only kernel dependencies are the
// two handle calls (tests/ssl_trace_test.c stubs them the same way).
uint32_t kernel_new_handle(KObject *o) { (void)o; return 1; }
KObject *handle_get(uint32_t h) { (void)h; return NULL; }
volatile int g_rt_unwind;
void kernel_ungated_begin(void) {}
void kernel_ungated_end(void) {}

uint64_t plat_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
bool plat_is_steam_deck(void) { return false; }
uint64_t plat_total_ram(void) { return 0; }

// settings.c's ini handling would go to runtime/hle/bindings.c in the runtime; the settings this test reads (online,
// nextendo) never touch them.
bool bind_settings_load(const char *key, const char *val) {
    (void)key, (void)val;
    return false;
}
void bind_settings_save(FILE *f) { (void)f; }
int16_t g_bind_key[BIND_KEY_COUNT];

// nextendo_trust_load's file lookup: never used here (the test trust replaces the store), present so the link works.
bool rt_resource(const char *name, const char *dev_rel, char *out, size_t n) {
    if (dev_rel && *dev_rel && access(dev_rel, F_OK) == 0 && (size_t)snprintf(out, n, "%s", dev_rel) < n) return true;
    if (name && *name && access(name, F_OK) == 0 && (size_t)snprintf(out, n, "%s", name) < n) return true;
    return false;
}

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

// The ssl module's results (runtime/services/ssl.c; Switchbrew's table).
#define SSL_RES(desc) MAKE_RESULT(123, (desc))
enum { R_IO_WOULD_BLOCK = 204, R_NO_CONNECTION = 208, R_BAD_DOMAIN = 301, R_UNKNOWN_CA = 308 };

// ------------------------------------------------------------------ one IPC request
typedef struct {
    uint8_t raw[0x100];   // the command's data
    uint8_t data[0x200];  // the response's data
    IpcReq req;
    IpcResp resp;
} Call;

static void call_init(Call *c, uint32_t cmd) {
    memset(c, 0, sizeof *c);
    c->req.cmd = cmd;
    c->req.data = c->raw;
}

static void in32(Call *c, int32_t v) { memcpy(c->raw + c->req.data_size, &v, 4), c->req.data_size += 4; }

static void in64(Call *c, uint64_t v) { memcpy(c->raw + c->req.data_size, &v, 8), c->req.data_size += 8; }

// A buffer in host memory: in (a: the command's input) or out (b: what it answers into). Guest addresses are host
// addresses, so a plain pointer is the guest's.
static void buf(Call *c, void *mem, uint64_t size, bool is_out) {
    if (is_out) {
        IpcBuf *b = &c->req.b[c->req.nb++];
        b->addr = (uint64_t)(uintptr_t)mem, b->size = size;
    } else {
        IpcBuf *a = &c->req.a[c->req.na++];
        a->addr = (uint64_t)(uintptr_t)mem, a->size = size;
    }
}

static void call_run(Call *c, Service *s) {
    memset(&c->resp, 0, sizeof c->resp);
    s->handler(s, &c->req, &c->resp);
    memcpy(c->data, c->resp.data, c->resp.data_size < sizeof c->data ? c->resp.data_size : sizeof c->data);
}

static int32_t out_i32(Call *c, int off) {
    int32_t v;
    memcpy(&v, c->data + off, 4);
    return v;
}

static uint32_t out_u32(Call *c, int off) {
    uint32_t v;
    memcpy(&v, c->data + off, 4);
    return v;
}

// ------------------------------------------------------------------ the guest's socket (bsd.c)
enum { AF_INET_G = 2, SOCK_STREAM_G = 1, E_INPROGRESS = 115 };
enum { G_F_SETFL = 4, O_NONBLOCK_G = 0x800 };

typedef struct __attribute__((packed)) {  // the guest's sockaddr_in (FreeBSD: sin_len, sin_family, sin_port network order)
    uint8_t len, family;
    uint16_t port;
    uint8_t addr[4];
    uint8_t zero[8];
} GSockAddr;

typedef struct {
    int32_t ret;
    uint32_t errno_;
    uint32_t result;
} Ret;

static Ret run_bsd(Call *c) {
    memset(&c->resp, 0, sizeof c->resp);
    test_bsd_u(NULL, &c->req, &c->resp);
    memcpy(c->data, c->resp.data, c->resp.data_size < sizeof c->data ? c->resp.data_size : sizeof c->data);
    Ret r = {out_i32(c, 0), out_u32(c, 4), c->resp.result};
    return r;
}

static void gsockaddr(GSockAddr *g, uint32_t ipv4, uint16_t port) {
    memset(g, 0, sizeof *g);
    g->len = 16, g->family = AF_INET_G;
    g->port = (uint16_t)((port >> 8) | (port << 8));  // network order, as the SDK stores it
    g->addr[0] = (uint8_t)(ipv4 >> 24), g->addr[1] = (uint8_t)(ipv4 >> 16), g->addr[2] = (uint8_t)(ipv4 >> 8),
    g->addr[3] = (uint8_t)ipv4;
}

// Socket(AF_INET, SOCK_STREAM) -> fd
static int guest_socket(void) {
    Call c;
    call_init(&c, 2);
    in32(&c, AF_INET_G), in32(&c, SOCK_STREAM_G), in32(&c, 0);
    Ret r = run_bsd(&c);
    return r.ret >= 0 ? r.ret : -1;
}

// Connect(fd) to 127.0.0.1:<port>; then, if asked, the guest makes it non-blocking (fcntl F_SETFL O_NONBLOCK).
static bool guest_connect(int fd, uint16_t port, bool nonblock) {
    GSockAddr a;
    gsockaddr(&a, 0x7F000001u, port);
    Call c;
    call_init(&c, 14);
    in32(&c, fd);
    buf(&c, &a, sizeof a, false);
    Ret r = run_bsd(&c);
    if (r.ret != 0) return false;
    if (nonblock) {
        call_init(&c, 20);
        in32(&c, fd), in32(&c, G_F_SETFL), in32(&c, O_NONBLOCK_G);
        r = run_bsd(&c);
        if (r.ret != 0) return false;
    }
    return true;
}

static void guest_close(int fd) {
    Call c;
    call_init(&c, 26);
    in32(&c, fd);
    run_bsd(&c);
}

// ------------------------------------------------------------------ generated certificates (as tests/tls_test.c)
static mbedtls_entropy_context g_entropy;
static mbedtls_ctr_drbg_context g_drbg;

static bool test_rng_init(void) {
    mbedtls_entropy_init(&g_entropy);
    mbedtls_ctr_drbg_init(&g_drbg);
    static const unsigned char personal[] = "odyssey-ssl-service-test";
    return mbedtls_ctr_drbg_seed(&g_drbg, mbedtls_entropy_func, &g_entropy, personal, sizeof personal - 1) == 0;
}

typedef struct {
    mbedtls_pk_context key;
    mbedtls_x509_crt crt;
    char subject[256];
    char pem[4096];
} Cert;

// An EC P-256 certificate. issuer == NULL: self-signed (the CA). san: a DNS name for a leaf certificate, or NULL.
static bool cert_make(Cert *c, const char *subject, const char *san, bool is_ca, Cert *issuer,
                      unsigned char serial) {
    memset(c, 0, sizeof *c);
    snprintf(c->subject, sizeof c->subject, "%s", subject);
    mbedtls_pk_init(&c->key);
    mbedtls_x509_crt_init(&c->crt);

    bool ok = false;
    mbedtls_x509write_cert w;
    mbedtls_x509write_crt_init(&w);
    unsigned char serial_raw[1] = {serial};

    if (mbedtls_pk_setup(&c->key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) != 0) goto out;
    if (mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(c->key), mbedtls_ctr_drbg_random, &g_drbg) != 0)
        goto out;

    mbedtls_x509write_crt_set_version(&w, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&w, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&w, &c->key);
    mbedtls_x509write_crt_set_issuer_key(&w, issuer ? &issuer->key : &c->key);
    if (mbedtls_x509write_crt_set_serial_raw(&w, serial_raw, sizeof serial_raw) != 0) goto out;
    if (mbedtls_x509write_crt_set_subject_name(&w, subject) != 0) goto out;
    if (mbedtls_x509write_crt_set_issuer_name(&w, issuer ? issuer->subject : subject) != 0) goto out;
    if (mbedtls_x509write_crt_set_validity(&w, "20260101000000", "20360101000000") != 0) goto out;
    if (mbedtls_x509write_crt_set_basic_constraints(&w, is_ca ? 1 : 0, is_ca ? -1 : 0) != 0) goto out;
    if (mbedtls_x509write_crt_set_key_usage(&w, is_ca ? (MBEDTLS_X509_KU_KEY_CERT_SIGN | MBEDTLS_X509_KU_CRL_SIGN)
                                                      : MBEDTLS_X509_KU_DIGITAL_SIGNATURE) != 0)
        goto out;
    if (is_ca && mbedtls_x509write_crt_set_subject_key_identifier(&w) != 0) goto out;
    if (san) {
        mbedtls_x509_san_list san_list;
        memset(&san_list, 0, sizeof san_list);
        san_list.node.type = MBEDTLS_X509_SAN_DNS_NAME;
        san_list.node.san.unstructured_name.p = (unsigned char *)san;
        san_list.node.san.unstructured_name.len = strlen(san);
        if (mbedtls_x509write_crt_set_subject_alternative_name(&w, &san_list) != 0) goto out;
    }
    if (mbedtls_x509write_crt_pem(&w, (unsigned char *)c->pem, sizeof c->pem, mbedtls_ctr_drbg_random, &g_drbg) != 0)
        goto out;
    if (mbedtls_x509_crt_parse(&c->crt, (const unsigned char *)c->pem, strlen(c->pem) + 1) != 0) goto out;
    ok = true;
out:
    if (!ok) {
        fprintf(stderr, "cert_make(%s) failed\n", subject);
        mbedtls_x509_crt_free(&c->crt);
        mbedtls_pk_free(&c->key);
        mbedtls_x509write_crt_free(&w);
        return false;
    }
    mbedtls_x509write_crt_free(&w);
    return true;
}

static void cert_free(Cert *c) {
    mbedtls_x509_crt_free(&c->crt);
    mbedtls_pk_free(&c->key);
}

static void cert_pin(const Cert *c, uint8_t pin[32]) {
    if (mbedtls_sha256(c->crt.raw.p, c->crt.raw.len, pin, 0) != 0) memset(pin, 0, 32);
}

// ------------------------------------------------------------------ the test server (one connection, as tests/tls_test.c)
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

typedef struct {
    const Cert *cert;
    int lfd;
    int port;
    pthread_t thread;
    char sni[256];
    bool sni_seen;
    char alpn[64];
    bool handshake_ok;
    int handshake_error;
    size_t echoed;
} Server;

static int server_sni_cb(void *p, mbedtls_ssl_context *ssl, const unsigned char *name, size_t len) {
    (void)ssl;
    Server *s = p;
    size_t n = len < sizeof s->sni - 1 ? len : sizeof s->sni - 1;
    memcpy(s->sni, name, n);
    s->sni[n] = 0;
    s->sni_seen = true;
    return 0;
}

static int srv_send(void *ctx, const unsigned char *buf, size_t len) {
    int fd = (int)(intptr_t)ctx;
    if (len > 16384) len = 16384;
    for (;;) {
        ssize_t r = send(fd, buf, len, MSG_NOSIGNAL);
        if (r >= 0) return (int)r;
        if (errno == EINTR) continue;
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }
}

static int srv_recv(void *ctx, unsigned char *buf, size_t len) {
    int fd = (int)(intptr_t)ctx;
    if (len > 16384) len = 16384;
    for (;;) {
        ssize_t r = recv(fd, buf, len, 0);
        if (r >= 0) return (int)r;
        if (errno == EINTR) continue;
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }
}

static void *server_main(void *arg) {
    Server *s = arg;
    static const char *const alpn[] = {"http/1.1", NULL};
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    bool ssl_up = false, conf_up = false, rng_up = false;
    int fd = -1;

    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_ssl_config_init(&conf);
    mbedtls_ssl_init(&ssl);

    static const unsigned char personal[] = "odyssey-ssl-service-test-server";
    if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, personal, sizeof personal - 1) != 0) goto out;
    rng_up = true;

    {
        struct pollfd p = {.fd = s->lfd, .events = POLLIN};
        if (poll(&p, 1, 10000) <= 0) {
            s->handshake_error = -1;
            goto out;
        }
    }
    fd = accept(s->lfd, NULL, NULL);
    if (fd < 0) {
        s->handshake_error = -1;
        goto out;
    }

    int ret = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                          MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret != 0) {
        s->handshake_error = ret;
        goto out;
    }
    conf_up = true;
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);  // the test client is the side under test
    mbedtls_ssl_conf_ca_chain(&conf, NULL, NULL);
    if (mbedtls_ssl_conf_own_cert(&conf, (mbedtls_x509_crt *)&s->cert->crt, (mbedtls_pk_context *)&s->cert->key) != 0) {
        s->handshake_error = -2;
        goto out;
    }
    if (mbedtls_ssl_conf_alpn_protocols(&conf, (const char **)alpn) != 0) {
        s->handshake_error = -3;
        goto out;
    }
    mbedtls_ssl_conf_sni(&conf, server_sni_cb, s);
    if (mbedtls_ssl_setup(&ssl, &conf) != 0) {
        s->handshake_error = -4;
        goto out;
    }
    ssl_up = true;
    mbedtls_ssl_set_bio(&ssl, (void *)(intptr_t)fd, srv_send, srv_recv, NULL);

    ret = mbedtls_ssl_handshake(&ssl);
    s->handshake_error = ret;
    if (ret != 0) goto out;
    s->handshake_ok = true;
    const char *p = mbedtls_ssl_get_alpn_protocol(&ssl);
    if (p) snprintf(s->alpn, sizeof s->alpn, "%s", p);

    for (;;) {
        unsigned char buf[512];
        int r = mbedtls_ssl_read(&ssl, buf, sizeof buf);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (r <= 0) break;
        size_t off = 0;
        while (off < (size_t)r) {
            int w = mbedtls_ssl_write(&ssl, buf + off, (size_t)r - off);
            if (w == MBEDTLS_ERR_SSL_WANT_READ || w == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (w <= 0) break;
            off += (size_t)w;
        }
        s->echoed += off;
        if (off != (size_t)r) break;
    }
    mbedtls_ssl_close_notify(&ssl);

out:
    if (ssl_up) mbedtls_ssl_free(&ssl);
    if (conf_up) mbedtls_ssl_config_free(&conf);
    if (rng_up) mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    if (fd >= 0) close(fd);
    close(s->lfd);
    return NULL;
}

static bool server_start(Server *s, const Cert *cert) {
    memset(s, 0, sizeof *s);
    s->cert = cert;
    s->lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (s->lfd < 0) return false;
    int one = 1;
    setsockopt(s->lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = 0;
    if (bind(s->lfd, (struct sockaddr *)&a, sizeof a) != 0 || listen(s->lfd, 4) != 0) {
        close(s->lfd);
        return false;
    }
    socklen_t alen = sizeof a;
    if (getsockname(s->lfd, (struct sockaddr *)&a, &alen) != 0) {
        close(s->lfd);
        return false;
    }
    s->port = ntohs(a.sin_port);
    if (pthread_create(&s->thread, NULL, server_main, s) != 0) {
        close(s->lfd);
        return false;
    }
    return true;
}

static void server_join(Server *s) { pthread_join(s->thread, NULL); }

// ------------------------------------------------------------------ ssl objects and commands
static Service g_ssl = {.name = "ssl", .handler = test_ssl};

static Service *context_new(void) {
    Call c;
    call_init(&c, 0);
    in32(&c, 2), in32(&c, 0), in64(&c, 0);  // SslVersion bitmask 2, pad, pid placeholder
    call_run(&c, &g_ssl);
    check(c.resp.result == 0 && c.resp.nobjects == 1, "CreateContext -> result %#x, %d object(s)", c.resp.result,
          c.resp.nobjects);
    if (c.resp.nobjects != 1) return NULL;
    Service *ctx = c.resp.objects[0];
    check(!strcmp(ctx->name, "ISslContext"), "the object is %s", ctx->name);
    return ctx;
}

static Service *connection_new(Service *ctx) {
    Call c;
    call_init(&c, 2);
    call_run(&c, ctx);
    check(c.resp.result == 0 && c.resp.nobjects == 1, "CreateConnection -> result %#x, %d object(s)", c.resp.result,
          c.resp.nobjects);
    if (c.resp.nobjects != 1) return NULL;
    Service *conn = c.resp.objects[0];
    check(!strcmp(conn->name, "ISslConnection"), "the object is %s", conn->name);
    return conn;
}

static uint32_t conn_set_socket(Service *conn, int fd) {
    Call c;
    call_init(&c, 0);
    in32(&c, fd);
    call_run(&c, conn);
    return c.resp.result;
}

static uint32_t conn_set_host(Service *conn, const char *host) {
    Call c;
    call_init(&c, 1);
    buf(&c, (void *)host, strlen(host) + 1, false);
    call_run(&c, conn);
    return c.resp.result;
}

static uint32_t conn_set_mode(Service *conn, int32_t mode) {
    Call c;
    call_init(&c, 3);
    in32(&c, mode);
    call_run(&c, conn);
    return c.resp.result;
}

static uint32_t conn_handshake(Service *conn) {
    Call c;
    call_init(&c, 8);
    call_run(&c, conn);
    return c.resp.result;
}

// DoHandshakeGetServerCert: result, the DER in the out buffer, its size and the certificate count.
static uint32_t conn_handshake_cert(Service *conn, void *mem, uint32_t size, uint32_t *got, uint32_t *count) {
    Call c;
    call_init(&c, 9);
    buf(&c, mem, size, true);
    call_run(&c, conn);
    *got = c.resp.data_size >= 4 ? out_u32(&c, 0) : 0;
    *count = c.resp.data_size >= 8 ? out_u32(&c, 4) : 0;
    return c.resp.result;
}

static uint32_t conn_poll(Service *conn, uint32_t events, uint32_t timeout_ms, uint32_t *got) {
    Call c;
    call_init(&c, 14);
    in32(&c, (int32_t)events), in32(&c, (int32_t)timeout_ms);
    call_run(&c, conn);
    *got = c.resp.data_size >= 4 ? out_u32(&c, 0) : 0;
    return c.resp.result;
}

static uint32_t conn_read(Service *conn, void *mem, uint32_t size, uint32_t *got) {
    Call c;
    call_init(&c, 10);
    buf(&c, mem, size, true);
    call_run(&c, conn);
    *got = c.resp.data_size >= 4 ? out_u32(&c, 0) : 0;
    return c.resp.result;
}

static uint32_t conn_write(Service *conn, const void *mem, uint32_t size, uint32_t *done) {
    Call c;
    call_init(&c, 11);
    buf(&c, (void *)mem, size, false);
    call_run(&c, conn);
    *done = c.resp.data_size >= 4 ? out_u32(&c, 0) : 0;
    return c.resp.result;
}

static uint32_t conn_verify_error(Service *conn) {
    Call c;
    call_init(&c, 15);
    call_run(&c, conn);
    return c.resp.result;
}

static void service_close(Service *s) {
    if (s && s->on_close) s->on_close(s);
}

// ------------------------------------------------------------------ 1: Nextendo off is the generic stub
#ifndef _WIN32
static bool stub_check(void) {
    Service ssl = {.name = "ssl", .handler = test_ssl};
    Call c;
    call_init(&c, 0);
    in32(&c, 2), in32(&c, 0), in64(&c, 0);
    IpcResp got = {0}, ref = {0};
    test_ssl(&ssl, &c.req, &got);
    ipc_stub_handler(&ssl, &c.req, &ref);
    return got.result == ref.result && got.nobjects == 0 && ref.nobjects == 0 && got.data_size == 0x40 &&
           ref.data_size == 0x40 && !memcmp(got.data, ref.data, 0x40);
}

static int child_stub_check(void) { return stub_check() ? 0 : 1; }
#endif

// ------------------------------------------------------------------ 3: a blocking handshake, SNI, ALPN, echo
static void test_blocking(const TlsTrust *trust, const Cert *leaf) {
    (void)trust;
    Server s;
    check(server_start(&s, leaf), "3  server listening on 127.0.0.1:%u", s.port);
    int fd = guest_socket();
    check(fd >= 0 && guest_connect(fd, (uint16_t)s.port, false), "3  guest socket fd %d connected through bsd.c", fd);
    Service *ctx = context_new(), *conn = ctx ? connection_new(ctx) : NULL;
    if (!conn) return;
    check(conn_set_socket(conn, fd) == 0, "3  SetSocketDescriptor(%d)", fd);
    const char *host = "nex.test.invalid";
    check(conn_set_host(conn, host) == 0, "3  SetHostName(\"%s\")", host);

    uint32_t r = conn_handshake(conn);
    check(r == 0, "3  blocking DoHandshake -> %#x (ok)", r);

    uint32_t done = 0;
    r = conn_write(conn, "ping", 4, &done);
    check(r == 0 && done == 4, "3  Write -> result %#x, %u bytes", r, done);
    char got[8] = {0};
    uint32_t got_n = 0;
    r = conn_read(conn, got, sizeof got, &got_n);
    check(r == 0 && got_n == 4 && !memcmp(got, "ping", 4), "3  Read -> result %#x, %u bytes, \"%.*s\"", r, got_n,
          (int)got_n, got);

    unsigned char der[1024] = {0};
    uint32_t der_n = 0, der_count = 0;
    r = conn_handshake_cert(conn, der, sizeof der, &der_n, &der_count);
    check(r == 0 && der_n > 0 && der_n <= sizeof der && der_count == 1 && der[0] == 0x30,
          "3  DoHandshakeGetServerCert -> result %#x, %u bytes, %u certificate(s), DER SEQUENCE %#x", r, der_n,
          der_count, der_n ? der[0] : 0);

    service_close(conn);
    guest_close(fd);
    server_join(&s);
    check(s.sni_seen && !strcmp(s.sni, host), "3  the server saw SNI \"%s\"", s.sni);
    check(s.handshake_ok, "3  the server's handshake completed (%d)", s.handshake_error);
    check(!strcmp(s.alpn, "http/1.1"), "3  the server negotiated ALPN \"%s\"", s.alpn);
    check(s.echoed == 4, "3  the server echoed %zu bytes", s.echoed);
    service_close(ctx);
}

// ------------------------------------------------------------------ 4: non-blocking: IoWouldBlock, Poll, then done
static void test_nonblocking(const TlsTrust *trust, const Cert *leaf) {
    (void)trust;
    Server s;
    check(server_start(&s, leaf), "4  server listening on 127.0.0.1:%u", s.port);
    int fd = guest_socket();
    check(fd >= 0 && guest_connect(fd, (uint16_t)s.port, true), "4  guest socket fd %d connected (non-blocking)", fd);
    Service *ctx = context_new(), *conn = ctx ? connection_new(ctx) : NULL;
    if (!conn) return;
    check(conn_set_socket(conn, fd) == 0, "4  SetSocketDescriptor(%d)", fd);
    check(conn_set_mode(conn, 2) == 0, "4  SetIoMode(NonBlocking)");
    const char *host = "nex.test.invalid";
    check(conn_set_host(conn, host) == 0, "4  SetHostName(\"%s\")", host);

    uint32_t r = conn_handshake(conn);
    check(r == SSL_RES(R_IO_WOULD_BLOCK), "4  non-blocking DoHandshake -> %#x (IoWouldBlock)", r);
    if (r == 0) {
        check(0, "4  the handshake completed without a step: the Poll path was not exercised");
    } else {
        bool done = false;
        for (int i = 0; i < 100 && !done; i++) {
            uint32_t ev = 0;
            r = conn_poll(conn, 1, 5000, &ev);  // Read
            check(r == 0 && (ev & 1), "4  Poll(Read) -> result %#x, events %#x", r, ev);
            if (r != 0 || !(ev & 1)) break;
            r = conn_handshake(conn);
            if (r == 0) done = true;
            else check(r == SSL_RES(R_IO_WOULD_BLOCK), "4  DoHandshake again -> %#x (IoWouldBlock)", r);
            if (r != 0 && r != SSL_RES(R_IO_WOULD_BLOCK)) break;
        }
        check(done, "4  the non-blocking handshake completes through Poll + DoHandshake");
    }

    // Write: a full record usually goes at once; if it would block, poll for Write and try the rest.
    static const char ping[4] = {'p', 'i', 'n', 'g'};
    uint32_t sent = 0;
    for (int i = 0; i < 100 && sent < 4; i++) {
        uint32_t n = 0;
        r = conn_write(conn, ping + sent, 4 - sent, &n);
        sent += n;
        if (r == 0) {
            if (n == 0) break;
            continue;
        }
        check(r == SSL_RES(R_IO_WOULD_BLOCK), "4  Write -> result %#x", r);
        if (r != SSL_RES(R_IO_WOULD_BLOCK)) break;
        uint32_t ev = 0;
        conn_poll(conn, 2, 5000, &ev);  // Write
    }
    check(sent == 4, "4  non-blocking Write sent %u bytes", sent);

    char got[8] = {0};
    uint32_t got_n = 0;
    for (int i = 0; i < 100 && got_n < 4; i++) {
        uint32_t n = 0;
        r = conn_read(conn, got + got_n, 4 - got_n, &n);
        got_n += n;
        if (r == 0) {
            if (n == 0) break;
            continue;
        }
        check(r == SSL_RES(R_IO_WOULD_BLOCK), "4  Read -> result %#x", r);
        if (r != SSL_RES(R_IO_WOULD_BLOCK)) break;
        uint32_t ev = 0;
        conn_poll(conn, 1, 5000, &ev);  // Read
    }
    check(got_n == 4 && !memcmp(got, "ping", 4), "4  non-blocking Read got %u bytes, \"%.*s\"", got_n, (int)got_n, got);

    service_close(conn);
    guest_close(fd);
    server_join(&s);
    check(s.sni_seen && !strcmp(s.sni, host), "4  the server saw SNI \"%s\"", s.sni);
    check(s.handshake_ok, "4  the server's handshake completed (%d)", s.handshake_error);
    check(s.echoed == 4, "4  the server echoed %zu bytes", s.echoed);
    service_close(ctx);
}

// ------------------------------------------------------------------ 5/6/7: refusals
static void test_bad_name(const TlsTrust *trust, const Cert *leaf) {
    (void)trust;
    Server s;
    check(server_start(&s, leaf), "5  server listening on 127.0.0.1:%u", s.port);
    int fd = guest_socket();
    check(fd >= 0 && guest_connect(fd, (uint16_t)s.port, false), "5  guest socket fd %d connected", fd);
    Service *ctx = context_new(), *conn = ctx ? connection_new(ctx) : NULL;
    if (!conn) return;
    conn_set_socket(conn, fd);
    conn_set_host(conn, "other.test.invalid");
    uint32_t r = conn_handshake(conn);
    check(r == SSL_RES(R_BAD_DOMAIN), "5  a host name the certificate does not have -> %#x (InvalidCertDomain 301)", r);
    uint32_t ve = conn_verify_error(conn);
    check(ve == SSL_RES(R_BAD_DOMAIN), "5  GetVerifyCertError -> %#x (301)", ve);
    service_close(conn);
    guest_close(fd);
    server_join(&s);
    service_close(ctx);
}

static void test_unknown_ca(const TlsTrust *trust, const Cert *rogue_leaf) {
    (void)trust;
    Server s;
    check(server_start(&s, rogue_leaf), "6  rogue server listening on 127.0.0.1:%u", s.port);
    int fd = guest_socket();
    check(fd >= 0 && guest_connect(fd, (uint16_t)s.port, false), "6  guest socket fd %d connected", fd);
    Service *ctx = context_new(), *conn = ctx ? connection_new(ctx) : NULL;
    if (!conn) return;
    conn_set_socket(conn, fd);
    conn_set_host(conn, "nex.test.invalid");
    uint32_t r = conn_handshake(conn);
    check(r == SSL_RES(R_UNKNOWN_CA), "6  a certificate from another CA -> %#x (UnknownCa 308)", r);
    service_close(conn);
    guest_close(fd);
    server_join(&s);
    service_close(ctx);
}

static void test_no_host(const TlsTrust *trust) {
    (void)trust;
    int fd = guest_socket();
    check(fd >= 0, "7  a guest socket fd %d (not connected: the check is before any socket use)", fd);
    Service *ctx = context_new(), *conn = ctx ? connection_new(ctx) : NULL;
    if (!conn) return;
    conn_set_socket(conn, fd);
    uint32_t r = conn_handshake(conn);
    check(r == SSL_RES(R_NO_CONNECTION), "7  DoHandshake with no host name -> %#x (NoConnection 208)", r);
    service_close(conn);
    guest_close(fd);
    service_close(ctx);
}

// ------------------------------------------------------------------ main
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#ifdef SIGPIPE
    signal(SIGPIPE, SIG_IGN);
#endif
    if (psa_crypto_init() != PSA_SUCCESS || !test_rng_init()) {
        fprintf(stderr, "FAIL: mbedTLS initialisation\n");
        return 1;
    }

    Cert ca, leaf, rogue_ca, rogue_leaf;
    bool made = cert_make(&ca, "CN=W-F SSL Service Test CA,O=Super Odyssey Test", NULL, true, NULL, 1) &&
                cert_make(&leaf, "CN=nex.test.invalid", "nex.test.invalid", false, &ca, 2) &&
                cert_make(&rogue_ca, "CN=W-F SSL Service Rogue CA,O=Super Odyssey Test", NULL, true, NULL, 3) &&
                cert_make(&rogue_leaf, "CN=nex.test.invalid", "nex.test.invalid", false, &rogue_ca, 4);
    if (!made) {
        fprintf(stderr, "FAIL: could not create the test certificates\n");
        return 1;
    }

    uint8_t pin[32];
    cert_pin(&ca, pin);
    char why[256];
    TlsTrust *trust = tls_trust_from_pem(ca.pem, strlen(ca.pem) + 1, &pin, 1, why, sizeof why);
    if (!trust) {
        fprintf(stderr, "FAIL: the test trust store did not load: %s\n", why);
        return 1;
    }

    // 1. The off check first, in a child: ssl.c reads its settings once, and this process is about to turn Nextendo on.
#ifndef _WIN32
    pid_t pid = fork();
    if (pid == 0) {
        // (only the child loses them: the parent stays ODYSSEY_ONLINE=1 ODYSSEY_NEXTENDO=1 for the checks below)
        unsetenv("ODYSSEY_SSL_TRACE");
        unsetenv("ODYSSEY_NEXTENDO");
        unsetenv("ODYSSEY_ONLINE");
        _exit(child_stub_check());
    }
    if (pid > 0) {
        int status = 0;
        waitpid(pid, &status, 0);
        check(WIFEXITED(status) && WEXITSTATUS(status) == 0,
              "1  Nextendo off: CreateContext is the generic stub (result 0, 0x40 zero bytes, no object)");
    } else {
        check(0, "1  fork for the off check");
    }
#else
    printf("note: the off check needs fork(); skipped on Windows\n");
#endif

    // 2. The shared setting: the make target runs this with ODYSSEY_ONLINE=1 ODYSSEY_NEXTENDO=1.
    check(settings_online() != 0, "2  ODYSSEY_ONLINE=1: settings_online() is on");
    check(settings_nextendo() != 0, "2  ODYSSEY_NEXTENDO=1: settings_nextendo() is on");

    // The test-only trust store: this CA, never data/nextendo.
    ssl_test_set_trust(trust);

    test_blocking(trust, &leaf);
    test_nonblocking(trust, &leaf);
    test_bad_name(trust, &leaf);
    test_unknown_ca(trust, &rogue_leaf);
    test_no_host(trust);

    ssl_test_set_trust(NULL);
    tls_trust_free(trust);
    cert_free(&ca);
    cert_free(&leaf);
    cert_free(&rogue_ca);
    cert_free(&rogue_leaf);
    mbedtls_ctr_drbg_free(&g_drbg);
    mbedtls_entropy_free(&g_entropy);

    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
