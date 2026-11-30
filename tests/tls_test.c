// The TLS client layer (runtime/net/tls.c) against a real TLS server on 127.0.0.1, both built with the vendored mbedTLS:
// no fixture files and no outside network. Everything is made at run time: a test CA (EC P-256, self-signed, CA:TRUE), a
// server certificate for nex.test.invalid (SAN) signed by it, and a "rogue" CA and certificate for the same name.
//
// Checks (each printing PASS/FAIL; exit 1 on any failure):
//   1. pinned trust stores: the right pin loads, a wrong pin is refused with a reason, no pins are refused;
//   2. blocking socket: handshake, SNI seen by the server, ALPN http/1.1, "ping" echoed, verify flags 0;
//   3. non-blocking socket: the handshake's WANT_READ/WANT_WRITE loop with poll(), then the echo;
//   4. a host name mismatch (SNI other.test.invalid) is TLS_ERR_VERIFY with non-zero flags;
//   5. a server certificate from the rogue CA is TLS_ERR_VERIFY;
//   6. nextendo_trust_load (from the checkout root) loads data/nextendo with the real pins; a PEM whose certificate has
//      one DER byte changed is refused;
//   7. tls_conn_new with no trust store or no SNI refuses to make a connection.
//
// The runtime's rt_resource is stubbed here: the layer calls it to find data/nextendo, and this test runs from the
// checkout root, so the dev-relative path is the file. Nothing else of the runtime is linked.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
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

#include "../runtime/paths.h"
#include "../runtime/net/nextendo_trust.h"
#include "../runtime/net/tls.h"

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // (macOS: the test target is Linux; the server's sends must not raise SIGPIPE)
#endif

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

// The runtime's shipped-file lookup. Only the checkout path matters to this test: it is run from the repository root.
bool rt_resource(const char *name, const char *dev_rel, char *out, size_t n) {
    if (dev_rel && *dev_rel && access(dev_rel, F_OK) == 0 && (size_t)snprintf(out, n, "%s", dev_rel) < n) return true;
    if (name && *name && access(name, F_OK) == 0 && (size_t)snprintf(out, n, "%s", name) < n) return true;
    return false;
}

static bool read_file(const char *path, char **data, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) return fclose(f), false;
    long n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) return fclose(f), false;
    char *p = malloc((size_t)n + 1);
    if (!p) return fclose(f), false;
    size_t got = fread(p, 1, (size_t)n, f);
    fclose(f);
    if (got != (size_t)n) return free(p), false;
    p[got] = 0;
    *data = p;
    *len = got;
    return true;
}

// ------------------------------------------------------------------ one RNG for the test's certificates
static mbedtls_entropy_context g_entropy;
static mbedtls_ctr_drbg_context g_drbg;

static bool test_rng_init(void) {
    mbedtls_entropy_init(&g_entropy);
    mbedtls_ctr_drbg_init(&g_drbg);
    static const unsigned char personal[] = "odyssey-tls-test";
    return mbedtls_ctr_drbg_seed(&g_drbg, mbedtls_entropy_func, &g_entropy, personal, sizeof personal - 1) == 0;
}

// ------------------------------------------------------------------ generated certificates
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

// ------------------------------------------------------------------ the test server (one connection)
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
    if (len > 16384) len = 16384; // (a test, not a general transport)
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

    static const unsigned char personal[] = "odyssey-tls-test-server";
    if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, personal, sizeof personal - 1) != 0)
        goto out;
    rng_up = true;

    { // a bounded wait: a failed client connection must not leave the test hanging in accept()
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
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE); // the test client is the side under test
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

static int connect_local(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons((uint16_t)port);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

// ------------------------------------------------------------------ non-blocking helpers
static bool set_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    return fl >= 0 && fcntl(fd, F_SETFL, fl | O_NONBLOCK) == 0;
}

static TlsStatus handshake_poll(TlsConn *c, int fd) {
    for (int i = 0; i < 10000; i++) {
        TlsStatus st = tls_handshake(c);
        if (st == TLS_OK) return st;
        if (st != TLS_WANT_READ && st != TLS_WANT_WRITE) return st;
        struct pollfd p = {.fd = fd, .events = st == TLS_WANT_READ ? POLLIN : POLLOUT};
        int r = poll(&p, 1, 5000);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return TLS_ERR_IO; // a timeout or a poll error: the test must not hang
    }
    return TLS_ERR_HANDSHAKE;
}

static int write_poll(TlsConn *c, int fd, const void *buf, size_t n) {
    const unsigned char *p = buf;
    size_t done = 0;
    for (int i = 0; i < 10000 && done < n; i++) {
        int r = tls_write(c, p + done, n - done);
        // The TlsStatus values are positive: check them before reading a positive result as a byte count.
        if (r == TLS_WANT_READ || r == TLS_WANT_WRITE) {
            struct pollfd pf = {.fd = fd, .events = r == TLS_WANT_READ ? POLLIN : POLLOUT};
            if (poll(&pf, 1, 5000) <= 0) return TLS_ERR_IO;
            continue;
        }
        if (r <= 0) return r;
        done += (size_t)r;
    }
    return done == n ? (int)n : TLS_ERR_IO;
}

static int read_poll(TlsConn *c, int fd, void *buf, size_t n) {
    for (int i = 0; i < 10000; i++) {
        int r = tls_read(c, buf, n);
        if (r == TLS_WANT_READ || r == TLS_WANT_WRITE) {
            struct pollfd pf = {.fd = fd, .events = r == TLS_WANT_READ ? POLLIN : POLLOUT};
            if (poll(&pf, 1, 5000) <= 0) return TLS_ERR_IO;
            continue;
        }
        if (r == TLS_CLOSED || r < 0) return r;
        return r;
    }
    return TLS_ERR_IO;
}

// ------------------------------------------------------------------ checks
static void test_trust(const Cert *ca) {
    char why[256];
    uint8_t pin[32], wrong[32];
    cert_pin(ca, pin);
    memset(wrong, 0xA5, sizeof wrong);
    if (memcmp(wrong, pin, sizeof pin) == 0) wrong[0] ^= 0xFF;

    TlsTrust *t = tls_trust_from_pem(ca->pem, strlen(ca->pem) + 1, &pin, 1, why, sizeof why);
    check(t != NULL, "1a trusted PEM + its pin loads (%s)", t ? "ok" : why);
    tls_trust_free(t);

    t = tls_trust_from_pem(ca->pem, strlen(ca->pem), &wrong, 1, why, sizeof why);
    check(t == NULL && why[0] != 0, "1b a wrong pin is refused, with a reason (\"%s\")", why);
    tls_trust_free(t);

    why[0] = 0;
    t = tls_trust_from_pem(ca->pem, strlen(ca->pem), NULL, 0, why, sizeof why);
    check(t == NULL, "1c no pins is refused (%s)", why[0] ? why : "no reason");
    tls_trust_free(t);
}

static void test_blocking(const TlsTrust *trust, const Cert *leaf) {
    Server s;
    char why[256];
    check(server_start(&s, leaf), "2  server listening on 127.0.0.1:%d", s.port);
    int fd = connect_local(s.port);
    check(fd >= 0, "2  client connected");
    static const char *const alpn[] = {"http/1.1", NULL};
    TlsConn *c = tls_conn_new(trust, fd, "nex.test.invalid", alpn, why, sizeof why);
    check(c != NULL, "2  tls_conn_new (%s)", c ? "ok" : why);
    if (c) {
        TlsStatus st = tls_handshake(c);
        check(st == TLS_OK, "2  blocking handshake completes (%d)", (int)st);
        check(tls_verify_flags(c) == 0, "2  verify flags are 0 (0x%x)", tls_verify_flags(c));
        const char *got = tls_alpn(c);
        check(got && strcmp(got, "http/1.1") == 0, "2  ALPN is http/1.1 (%s)", got ? got : "none");

        const uint8_t *der = NULL;
        size_t der_len = 0;
        check(tls_peer_cert(c, &der, &der_len) && der_len > 0, "2  peer certificate is available (%zu bytes)",
              der_len);
        check(tls_pending(c) == 0, "2  nothing buffered before the echo");

        check(tls_write(c, "ping", 4) == 4, "2  write of \"ping\"");
        unsigned char buf[8] = {0};
        int r = tls_read(c, buf, sizeof buf);
        check(r == 4 && memcmp(buf, "ping", 4) == 0, "2  read echoed \"ping\" (%d bytes)", r);
        tls_close_notify(c);
        tls_conn_free(c);
    }
    close(fd);
    server_join(&s);
    check(s.sni_seen && strcmp(s.sni, "nex.test.invalid") == 0, "2  the server saw SNI \"%s\"", s.sni);
    check(s.handshake_ok, "2  the server's handshake completed (%d)", s.handshake_error);
    check(s.alpn[0] && strcmp(s.alpn, "http/1.1") == 0, "2  the server negotiated ALPN \"%s\"", s.alpn);
    check(s.echoed == 4, "2  the server echoed 4 bytes (%zu)", s.echoed);
}

static void test_nonblocking(const TlsTrust *trust, const Cert *leaf) {
    Server s;
    char why[256];
    check(server_start(&s, leaf), "3  server listening on 127.0.0.1:%d", s.port);
    int fd = connect_local(s.port);
    check(fd >= 0 && set_nonblock(fd), "3  client connected non-blocking");
    static const char *const alpn[] = {"http/1.1", NULL};
    TlsConn *c = tls_conn_new(trust, fd, "nex.test.invalid", alpn, why, sizeof why);
    check(c != NULL, "3  tls_conn_new (%s)", c ? "ok" : why);
    if (c) {
        TlsStatus st = handshake_poll(c, fd);
        check(st == TLS_OK, "3  non-blocking handshake completes through poll() (%d)", (int)st);
        check(tls_verify_flags(c) == 0, "3  verify flags are 0 (0x%x)", tls_verify_flags(c));
        int w = write_poll(c, fd, "ping", 4);
        check(w == 4, "3  non-blocking write of \"ping\" (%d)", w);
        unsigned char buf[8] = {0};
        size_t got = 0; // a non-blocking read may hand back part of the echo: keep reading until it is all there
        while (got < 4) {
            int r = read_poll(c, fd, buf + got, 4 - got);
            if (r == TLS_CLOSED || r <= 0) break;
            got += (size_t)r;
        }
        check(got == 4 && memcmp(buf, "ping", 4) == 0, "3  non-blocking read echoed \"ping\" (%zu bytes)", got);
        tls_close_notify(c);
        tls_conn_free(c);
    }
    close(fd);
    server_join(&s);
    check(s.sni_seen && strcmp(s.sni, "nex.test.invalid") == 0, "3  the server saw SNI \"%s\"", s.sni);
}

static void test_hostname_mismatch(const TlsTrust *trust, const Cert *leaf) {
    Server s;
    char why[256];
    check(server_start(&s, leaf), "4  server listening on 127.0.0.1:%d", s.port);
    int fd = connect_local(s.port);
    TlsConn *c = tls_conn_new(trust, fd, "other.test.invalid", NULL, why, sizeof why);
    check(c != NULL, "4  tls_conn_new (%s)", c ? "ok" : why);
    if (c) {
        TlsStatus st = tls_handshake(c);
        check(st == TLS_ERR_VERIFY, "4  a host name mismatch is TLS_ERR_VERIFY (%d)", (int)st);
        check(tls_verify_flags(c) != 0, "4  verify flags are non-zero (0x%x)", tls_verify_flags(c));
        tls_conn_free(c);
    }
    close(fd);
    server_join(&s);
    check(s.sni_seen && strcmp(s.sni, "other.test.invalid") == 0, "4  the server saw SNI \"%s\"", s.sni);
}

static void test_rogue(const TlsTrust *trust, const Cert *rogue_leaf) {
    Server s;
    char why[256];
    check(server_start(&s, rogue_leaf), "5  rogue server listening on 127.0.0.1:%d", s.port);
    int fd = connect_local(s.port);
    TlsConn *c = tls_conn_new(trust, fd, "nex.test.invalid", NULL, why, sizeof why);
    check(c != NULL, "5  tls_conn_new (%s)", c ? "ok" : why);
    if (c) {
        TlsStatus st = tls_handshake(c);
        check(st == TLS_ERR_VERIFY, "5  a certificate from another CA is TLS_ERR_VERIFY (%d)", (int)st);
        check(tls_verify_flags(c) != 0, "5  verify flags are non-zero (0x%x)", tls_verify_flags(c));
        tls_conn_free(c);
    }
    close(fd);
    server_join(&s);
}

static void test_nextendo(void) {
    char why[256];
    TlsTrust *t = nextendo_trust_load(why, sizeof why);
    check(t != NULL, "6a nextendo_trust_load loads data/nextendo with the real pins (%s)", t ? "ok" : why);
    tls_trust_free(t);

    // The shipped PEM again with one certificate byte changed: it parses, but its DER no longer hashes to a pin.
    char *pem = NULL;
    size_t pem_len = 0;
    bool got = read_file("data/nextendo/nextendo-network-ca.pem", &pem, &pem_len);
    check(got, "6b read data/nextendo/nextendo-network-ca.pem");
    if (got) {
        mbedtls_pem_context pc;
        mbedtls_pem_init(&pc);
        size_t use = 0;
        int r = mbedtls_pem_read_buffer(&pc, "-----BEGIN CERTIFICATE-----", "-----END CERTIFICATE-----",
                                        (const unsigned char *)pem, NULL, 0, &use);
        check(r == 0, "6c the shipped PEM decodes (%d)", r);
        if (r == 0) {
            size_t der_len = 0;
            const unsigned char *der = mbedtls_pem_get_buffer(&pc, &der_len);
            unsigned char *bad = malloc(der_len ? der_len : 1);
            unsigned char out[4096];
            size_t out_len = 0;
            if (bad && der_len > 0) {
                memcpy(bad, der, der_len);
                bad[der_len - 1] ^= 0x01; // the last signature byte
                r = mbedtls_pem_write_buffer("-----BEGIN CERTIFICATE-----\n", "-----END CERTIFICATE-----\n", bad,
                                             der_len, out, sizeof out, &out_len);
                check(r == 0, "6d re-encode the changed certificate (%d)", r);
                if (r == 0) {
                    TlsTrust *tampered =
                        tls_trust_from_pem((const char *)out, out_len, nextendo_root_pins, 2, why, sizeof why);
                    check(tampered == NULL && why[0] != 0,
                          "6e a certificate with one DER byte changed is refused (\"%s\")", why);
                    tls_trust_free(tampered);
                }
            } else {
                check(0, "6d allocate the changed certificate");
            }
            free(bad);
        }
        mbedtls_pem_free(&pc);
    }

    // The untouched text loads with the same pins (the load above went through the directory; this is the direct path).
    if (got && pem_len) {
        TlsTrust *same = tls_trust_from_pem(pem, pem_len, nextendo_root_pins, 2, why, sizeof why);
        check(same != NULL, "6f the untouched PEM loads with the real pins (%s)", same ? "ok" : why);
        tls_trust_free(same);
    }
    free(pem);
}

static void test_refusals(const TlsTrust *trust) {
    char why[256];
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    check(fd >= 0, "7  a socket for the refusal checks");
    TlsConn *c = tls_conn_new(NULL, fd, "nex.test.invalid", NULL, why, sizeof why);
    check(c == NULL && why[0] != 0, "7a no trust store is refused (\"%s\")", why);
    tls_conn_free(c);

    why[0] = 0;
    c = tls_conn_new(trust, fd, NULL, NULL, why, sizeof why);
    check(c == NULL && why[0] != 0, "7b no SNI is refused (\"%s\")", why);
    tls_conn_free(c);

    why[0] = 0;
    c = tls_conn_new(trust, fd, "", NULL, why, sizeof why);
    check(c == NULL && why[0] != 0, "7c an empty SNI is refused (\"%s\")", why);
    tls_conn_free(c);
    close(fd);
}

int main(void) {
    if (psa_crypto_init() != PSA_SUCCESS || !test_rng_init()) {
        fprintf(stderr, "FAIL: mbedTLS initialisation\n");
        return 1;
    }

    Cert ca, leaf, rogue_ca, rogue_leaf;
    bool made = cert_make(&ca, "CN=W-C TLS Test CA,O=Super Odyssey Test", NULL, true, NULL, 1) &&
                cert_make(&leaf, "CN=nex.test.invalid", "nex.test.invalid", false, &ca, 2) &&
                cert_make(&rogue_ca, "CN=W-C TLS Rogue CA,O=Super Odyssey Test", NULL, true, NULL, 3) &&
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

    test_trust(&ca);
    test_blocking(trust, &leaf);
    test_nonblocking(trust, &leaf);
    test_hostname_mismatch(trust, &leaf);
    test_rogue(trust, &rogue_leaf);
    test_nextendo();
    test_refusals(trust);

    tls_trust_free(trust);
    cert_free(&ca);
    cert_free(&leaf);
    cert_free(&rogue_ca);
    cert_free(&rogue_leaf);
    mbedtls_ctr_drbg_free(&g_drbg);
    mbedtls_entropy_free(&g_entropy);

    fprintf(stdout, "\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
