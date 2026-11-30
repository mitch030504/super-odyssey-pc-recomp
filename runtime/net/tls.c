// The TLS client layer (runtime/net/tls.h) on vendored mbedTLS 3.6 (third_party/mbedtls, unmodified; its default
// config in include/mbedtls/mbedtls_config.h). Why it exists and the Nextendo trust rule: docs/NEXTENDO.md, B2.
//
// The host socket stays the caller's: the BIO callbacks at the top only send() and recv() on it, and nothing here ever
// connects or closes it. A would-block send/recv becomes MBEDTLS_ERR_SSL_WANT_WRITE/READ, which mbedTLS passes back up
// and tls_handshake/tls_read/tls_write return as TLS_WANT_WRITE/TLS_WANT_READ; the caller then polls its socket and
// calls again with the same arguments. A blocking socket is the same code with the would-block case never taken.
//
// Verification is not a setting: the client config is always MBEDTLS_SSL_VERIFY_REQUIRED against the caller's pinned
// chain, and mbedtls_ssl_set_hostname() makes the SNI name the certificate's host name check too. There is no authmode
// parameter, environment switch or flag to lower it.
//
// Only the few socket calls and the would-block errno are per-platform (#ifdef _WIN32). mbedTLS itself is built from
// third_party/mbedtls/library/*.c by the Makefile for every platform.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <errno.h>
#include <sys/socket.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // (macOS: no MSG_NOSIGNAL; SO_NOSIGPIPE is set on the socket in tls_conn_new)
#endif
#endif

#include <dirent.h>
#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include "../rt.h"
#include "tls.h"

// PSA (mbedTLS 3.6's crypto backend, which TLS 1.3 needs) is initialised once per process, from whichever thread builds
// the first connection. pthread_once is available on every platform this runtime is built for (runtime/discord.c and
// runtime/hle/vi.c use it the same way).
static pthread_once_t tls_psa_once = PTHREAD_ONCE_INIT;
static int tls_psa_ret;

static void tls_psa_init_once(void) { tls_psa_ret = (int)psa_crypto_init(); }

static bool tls_psa_ok(void) {
    pthread_once(&tls_psa_once, tls_psa_init_once);
    return tls_psa_ret == (int)PSA_SUCCESS;
}

struct TlsTrust {
    mbedtls_x509_crt ca; // the pinned roots, as one chain (mbedtls_x509_crt_parse appends via next)
    int count;
};

struct TlsConn {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    char **alpn;           // copies: mbedtls_ssl_conf_alpn_protocols keeps the pointer it is given
    char *sni;
    bool handshaken;
    uint32_t verify_flags;
};

// ------------------------------------------------------------------ why strings
// A short reason for the caller. Never certificate contents, key material or application data.
static void tls_why(char *why, size_t why_size, const char *fmt, ...) {
    va_list ap;
    if (!why || why_size == 0) return;
    va_start(ap, fmt);
    vsnprintf(why, why_size, fmt, ap);
    va_end(ap);
}

// ------------------------------------------------------------------ socket BIO
// mbedTLS wants the transport's would-block as WANT_*, and any other failure as a negative error; the connection layer
// above turns those into TlsStatus.
static int tls_bio_send(void *ctx, const unsigned char *buf, size_t len) {
    intptr_t s = (intptr_t)ctx;
    if (len > (size_t)INT_MAX) len = (size_t)INT_MAX;
#ifdef _WIN32
    for (;;) {
        int r = send((SOCKET)(uintptr_t)s, (const char *)buf, (int)len, 0);
        if (r != SOCKET_ERROR) return r;
        int e = WSAGetLastError();
        if (e == WSAEWOULDBLOCK) return MBEDTLS_ERR_SSL_WANT_WRITE;
        if (e == WSAEINTR) continue;
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }
#else
    for (;;) {
        ssize_t r = send((int)s, buf, len, MSG_NOSIGNAL);
        if (r >= 0) return (int)r;
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) return MBEDTLS_ERR_SSL_WANT_WRITE;
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }
#endif
}

static int tls_bio_recv(void *ctx, unsigned char *buf, size_t len) {
    intptr_t s = (intptr_t)ctx;
    if (len > (size_t)INT_MAX) len = (size_t)INT_MAX;
#ifdef _WIN32
    for (;;) {
        int r = recv((SOCKET)(uintptr_t)s, (char *)buf, (int)len, 0);
        if (r != SOCKET_ERROR) return r;
        int e = WSAGetLastError();
        if (e == WSAEWOULDBLOCK) return MBEDTLS_ERR_SSL_WANT_READ;
        if (e == WSAEINTR) continue;
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }
#else
    for (;;) {
        ssize_t r = recv((int)s, buf, len, 0);
        if (r >= 0) return (int)r;
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) return MBEDTLS_ERR_SSL_WANT_READ;
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }
#endif
}

// ------------------------------------------------------------------ error mapping
// ret: what mbedTLS returned. handshaking selects the failure class: before the handshake ends every protocol error is
// a handshake error; afterwards a read/write failure is an I/O failure. A verify failure is always TLS_ERR_VERIFY, and
// the flags are kept for tls_verify_flags (the test and the ssl service both report them).
static TlsStatus tls_map_error(TlsConn *c, int ret, bool handshaking) {
    if (ret == 0) return handshaking ? TLS_OK : TLS_CLOSED;
    if (ret == MBEDTLS_ERR_SSL_WANT_READ) return TLS_WANT_READ;
    if (ret == MBEDTLS_ERR_SSL_WANT_WRITE) return TLS_WANT_WRITE;
    if (ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return TLS_CLOSED;
    if (ret == MBEDTLS_ERR_SSL_CONN_EOF) return handshaking ? TLS_ERR_HANDSHAKE : TLS_CLOSED;

    uint32_t v = mbedtls_ssl_get_verify_result(&c->ssl);
    if (v != 0xFFFFFFFFu) c->verify_flags = v;
    if (ret == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) return TLS_ERR_VERIFY;
    if (v != 0 && v != 0xFFFFFFFFu) return TLS_ERR_VERIFY; // a fatal alert after a rejected certificate
    if (ret == MBEDTLS_ERR_NET_SEND_FAILED || ret == MBEDTLS_ERR_NET_RECV_FAILED || ret == MBEDTLS_ERR_NET_CONN_RESET)
        return TLS_ERR_IO;
    return handshaking ? TLS_ERR_HANDSHAKE : TLS_ERR_IO;
}

// ------------------------------------------------------------------ trust stores
TlsTrust *tls_trust_from_pem(const char *pem, size_t len, const uint8_t (*pins)[32], int npins, char *why,
                             size_t why_size) {
    if (why && why_size) why[0] = 0;
    if (!pem || len == 0) {
        tls_why(why, why_size, "no PEM text");
        return NULL;
    }
    if (len > 32 * 1024 * 1024) {
        tls_why(why, why_size, "PEM text too large");
        return NULL;
    }
    if (!pins || npins <= 0) {
        tls_why(why, why_size, "no pins: a trust store without pinned certificates is not allowed");
        return NULL;
    }
    if (!tls_psa_ok()) {
        tls_why(why, why_size, "PSA crypto initialisation failed");
        return NULL;
    }

    // mbedtls_x509_crt_parse wants the PEM text NUL-terminated and buflen = its length including the NUL. The caller's
    // len need not include it, so copy: this also keeps the parser off a caller buffer that may not have a spare byte.
    char *text = malloc(len + 1);
    if (!text) {
        tls_why(why, why_size, "out of memory");
        return NULL;
    }
    memcpy(text, pem, len);
    text[len] = 0;

    TlsTrust *t = calloc(1, sizeof *t);
    if (!t) {
        free(text);
        tls_why(why, why_size, "out of memory");
        return NULL;
    }
    mbedtls_x509_crt_init(&t->ca);
    int ret = mbedtls_x509_crt_parse(&t->ca, (const unsigned char *)text, len + 1);
    free(text);
    if (ret != 0) { // negative: nothing parsed; positive: that many of the certificates failed (partial success)
        tls_why(why, why_size, "certificate parsing failed (%d)", ret);
        mbedtls_x509_crt_free(&t->ca);
        free(t);
        return NULL;
    }

    int index = 0;
    for (const mbedtls_x509_crt *crt = &t->ca; crt; crt = crt->next, index++) {
        uint8_t digest[32];
        if (crt->raw.len == 0 || mbedtls_sha256(crt->raw.p, crt->raw.len, digest, 0) != 0) {
            tls_why(why, why_size, "certificate %d has no usable DER", index + 1);
            mbedtls_x509_crt_free(&t->ca);
            free(t);
            return NULL;
        }
        bool pinned = false;
        for (int i = 0; i < npins; i++)
            if (memcmp(digest, pins[i], sizeof digest) == 0) {
                pinned = true;
                break;
            }
        if (!pinned) {
            tls_why(why, why_size, "certificate %d is not one of the %d pinned certificates", index + 1, npins);
            mbedtls_x509_crt_free(&t->ca);
            free(t);
            return NULL;
        }
        t->count++;
    }
    if (t->count == 0) {
        tls_why(why, why_size, "no certificates in the PEM text");
        mbedtls_x509_crt_free(&t->ca);
        free(t);
        return NULL;
    }
    return t;
}

static int cmp_names(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

TlsTrust *tls_trust_from_dir(const char *dir, const uint8_t (*pins)[32], int npins, char *why, size_t why_size) {
    if (why && why_size) why[0] = 0;
    if (!dir || !*dir) {
        tls_why(why, why_size, "no trust directory");
        return NULL;
    }
    DIR *d = opendir(dir);
    if (!d) {
        tls_why(why, why_size, "can't open %s", dir);
        return NULL;
    }

    char *names[256];
    size_t nnames = 0;
    bool list_failed = false;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        if (n < 4 || strcmp(e->d_name + n - 4, ".pem") != 0) continue;
        if (nnames == sizeof names / sizeof *names) {
            tls_why(why, why_size, "too many *.pem files in %s", dir);
            list_failed = true;
            break;
        }
        names[nnames] = strdup(e->d_name);
        if (!names[nnames]) {
            tls_why(why, why_size, "out of memory");
            list_failed = true;
            break;
        }
        nnames++;
    }
    closedir(d);
    if (list_failed) {
        for (size_t i = 0; i < nnames; i++) free(names[i]);
        return NULL;
    }
    if (!nnames) {
        tls_why(why, why_size, "no *.pem files in %s", dir);
        return NULL;
    }
    qsort(names, nnames, sizeof *names, cmp_names);

    char *pem = NULL;
    size_t total = 0;
    for (size_t i = 0; i < nnames; i++) {
        char path[1100];
        if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, names[i]) >= sizeof path) {
            tls_why(why, why_size, "%s/%s: path too long", dir, names[i]);
            goto fail;
        }
        FILE *f = fopen(path, "rb");
        if (!f) {
            tls_why(why, why_size, "can't read %s", path);
            goto fail;
        }
        if (fseek(f, 0, SEEK_END) != 0) {
            fclose(f);
            tls_why(why, why_size, "can't read %s", path);
            goto fail;
        }
        long size = ftell(f);
        if (size < 0 || size > 4 * 1024 * 1024 || total + (size_t)size > 16 * 1024 * 1024) {
            fclose(f);
            tls_why(why, why_size, "%s: too large", path);
            goto fail;
        }
        rewind(f);
        char *grown = realloc(pem, total + (size_t)size + 1);
        if (!grown) {
            fclose(f);
            tls_why(why, why_size, "out of memory");
            goto fail;
        }
        pem = grown;
        size_t got = fread(pem + total, 1, (size_t)size, f);
        fclose(f);
        if (got != (size_t)size) {
            tls_why(why, why_size, "can't read %s", path);
            goto fail;
        }
        total += got;
        pem[total] = 0; // (each file's text: the next one is appended after it)
    }

    TlsTrust *t = tls_trust_from_pem(pem, total, pins, npins, why, why_size);
    free(pem);
    for (size_t i = 0; i < nnames; i++) free(names[i]);
    return t;

fail:
    free(pem);
    for (size_t i = 0; i < nnames; i++) free(names[i]);
    return NULL;
}

void tls_trust_free(TlsTrust *t) {
    if (!t) return;
    mbedtls_x509_crt_free(&t->ca);
    free(t);
}

// ------------------------------------------------------------------ connections
static void tls_conn_cleanup(TlsConn *c) {
    if (!c) return;
    mbedtls_ssl_free(&c->ssl);
    mbedtls_ssl_config_free(&c->conf);
    mbedtls_ctr_drbg_free(&c->drbg);
    mbedtls_entropy_free(&c->entropy);
    if (c->alpn) {
        for (char **p = c->alpn; *p; p++) free(*p);
        free(c->alpn);
    }
    free(c->sni);
    free(c);
}

static bool tls_copy_alpn(TlsConn *c, const char *const *alpn) {
    if (!alpn || !alpn[0]) return true;
    size_t n = 0;
    while (alpn[n]) n++;
    if (n > 16) return false; // (mbedTLS' own ALPN list is short; a runaway list is a caller bug)
    c->alpn = calloc(n + 1, sizeof *c->alpn);
    if (!c->alpn) return false;
    for (size_t i = 0; i < n; i++) {
        c->alpn[i] = strdup(alpn[i]);
        if (!c->alpn[i]) return false;
    }
    return true;
}

TlsConn *tls_conn_new(const TlsTrust *t, intptr_t sock, const char *sni, const char *const *alpn, char *why,
                      size_t why_size) {
    if (why && why_size) why[0] = 0;
    if (!t) {
        tls_why(why, why_size, "no trust store");
        return NULL;
    }
    if (!sni || !*sni) {
        tls_why(why, why_size, "no SNI / host name");
        return NULL;
    }
#ifdef _WIN32
    if ((SOCKET)(uintptr_t)sock == INVALID_SOCKET) {
#else
    if (sock < 0) {
#endif
        tls_why(why, why_size, "no connected socket");
        return NULL;
    }
#ifdef SO_NOSIGPIPE
    { // macOS has no MSG_NOSIGNAL: a peer that resets must not raise SIGPIPE (runtime/services/bsd.c does the same)
        int one = 1;
        setsockopt((int)sock, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
    }
#endif
    if (!tls_psa_ok()) {
        tls_why(why, why_size, "PSA crypto initialisation failed");
        return NULL;
    }

    TlsConn *c = calloc(1, sizeof *c);
    if (!c) {
        tls_why(why, why_size, "out of memory");
        return NULL;
    }
    mbedtls_ssl_init(&c->ssl);
    mbedtls_ssl_config_init(&c->conf);
    mbedtls_entropy_init(&c->entropy);
    mbedtls_ctr_drbg_init(&c->drbg);
    c->sni = strdup(sni);
    if (!c->sni) {
        tls_why(why, why_size, "out of memory");
        tls_conn_cleanup(c);
        return NULL;
    }
    if (!tls_copy_alpn(c, alpn)) {
        tls_why(why, why_size, "can't copy the ALPN list");
        tls_conn_cleanup(c);
        return NULL;
    }

    static const unsigned char personal[] = "super-odyssey-tls";
    int ret = mbedtls_ctr_drbg_seed(&c->drbg, mbedtls_entropy_func, &c->entropy, personal, sizeof personal - 1);
    if (ret != 0) {
        tls_why(why, why_size, "entropy/DRBG initialisation failed (%d)", ret);
        tls_conn_cleanup(c);
        return NULL;
    }
    ret = mbedtls_ssl_config_defaults(&c->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret != 0) {
        tls_why(why, why_size, "TLS config failed (%d)", ret);
        tls_conn_cleanup(c);
        return NULL;
    }
    // Not a setting anywhere: the only mode is "verify the pinned chain and the SNI host name".
    mbedtls_ssl_conf_authmode(&c->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&c->conf, (mbedtls_x509_crt *)&t->ca, NULL);
    mbedtls_ssl_conf_rng(&c->conf, mbedtls_ctr_drbg_random, &c->drbg);
    if (c->alpn) {
        ret = mbedtls_ssl_conf_alpn_protocols(&c->conf, (const char **)c->alpn);
        if (ret != 0) {
            tls_why(why, why_size, "ALPN configuration failed (%d)", ret);
            tls_conn_cleanup(c);
            return NULL;
        }
    }
    ret = mbedtls_ssl_setup(&c->ssl, &c->conf);
    if (ret != 0) {
        tls_why(why, why_size, "TLS setup failed (%d)", ret);
        tls_conn_cleanup(c);
        return NULL;
    }
    ret = mbedtls_ssl_set_hostname(&c->ssl, sni);
    if (ret != 0) {
        tls_why(why, why_size, "host name setup failed (%d)", ret);
        tls_conn_cleanup(c);
        return NULL;
    }
    mbedtls_ssl_set_bio(&c->ssl, (void *)(intptr_t)sock, tls_bio_send, tls_bio_recv, NULL);
    LOG("[tls] %s: client on %s\n", sni, c->alpn ? c->alpn[0] : "(no ALPN)");
    return c;
}

TlsStatus tls_handshake(TlsConn *c) {
    if (!c) return TLS_ERR_ARG;
    if (c->handshaken) return TLS_OK;
    int ret = mbedtls_ssl_handshake(&c->ssl);
    if (ret == 0) {
        c->handshaken = true;
        uint32_t v = mbedtls_ssl_get_verify_result(&c->ssl);
        c->verify_flags = v == 0xFFFFFFFFu ? 0 : v;
        const char *proto = mbedtls_ssl_get_alpn_protocol(&c->ssl);
        const uint8_t *der = NULL;
        size_t der_len = 0;
        if (tls_peer_cert(c, &der, &der_len))
            LOG("[tls] %s: handshake ok (%s, alpn %s, cert %zu bytes, verify 0x%x)\n", c->sni,
                mbedtls_ssl_get_version(&c->ssl), proto ? proto : "(none)", der_len, c->verify_flags);
        else
            LOG("[tls] %s: handshake ok (%s, alpn %s, no peer cert, verify 0x%x)\n", c->sni,
                mbedtls_ssl_get_version(&c->ssl), proto ? proto : "(none)", c->verify_flags);
        return TLS_OK;
    }
    TlsStatus st = tls_map_error(c, ret, true);
    if (st != TLS_WANT_READ && st != TLS_WANT_WRITE)
        LOG("[tls] %s: handshake failed (%d), verify 0x%x\n", c->sni, ret, c->verify_flags);
    return st;
}

int tls_read(TlsConn *c, void *buf, size_t n) {
    if (!c || (!buf && n != 0)) return TLS_ERR_ARG;
    if (n == 0) return 0;
    for (;;) {
        int ret = mbedtls_ssl_read(&c->ssl, buf, n);
        if (ret == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue; // (a TLS 1.3 ticket between records)
        if (ret > 0) return ret;
        return (int)tls_map_error(c, ret, false);
    }
}

int tls_write(TlsConn *c, const void *buf, size_t n) {
    if (!c || (!buf && n != 0)) return TLS_ERR_ARG;
    if (n == 0) return 0;
    for (;;) {
        int ret = mbedtls_ssl_write(&c->ssl, buf, n);
        if (ret == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
        if (ret >= 0) return ret; // (may be less than n: call again with the rest)
        return (int)tls_map_error(c, ret, false);
    }
}

size_t tls_pending(const TlsConn *c) {
    if (!c) return 0;
    return mbedtls_ssl_get_bytes_avail(&c->ssl);
}

const char *tls_alpn(const TlsConn *c) {
    if (!c) return NULL;
    return mbedtls_ssl_get_alpn_protocol(&c->ssl);
}

uint32_t tls_verify_flags(const TlsConn *c) { return c ? c->verify_flags : 0; }

bool tls_peer_cert(const TlsConn *c, const uint8_t **der, size_t *len) {
    if (!c || !der || !len) return false;
    const mbedtls_x509_crt *crt = mbedtls_ssl_get_peer_cert(&c->ssl);
    if (!crt || !crt->raw.p || crt->raw.len == 0) return false;
    *der = crt->raw.p;
    *len = crt->raw.len;
    return true;
}

void tls_close_notify(TlsConn *c) {
    if (!c || !c->handshaken) return;
    int ret = mbedtls_ssl_close_notify(&c->ssl);
    // Best effort: a non-blocking socket may want a write (the alert is queued in mbedTLS and lost if the caller frees
    // now), and the peer may already be gone. Neither is worth failing a shutdown over.
    if (ret < 0 && ret != MBEDTLS_ERR_SSL_WANT_WRITE && ret != MBEDTLS_ERR_SSL_WANT_READ &&
        ret != MBEDTLS_ERR_NET_CONN_RESET && ret != MBEDTLS_ERR_SSL_CONN_EOF && ret != MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
        LOG("[tls] %s: close_notify failed (%d)\n", c->sni, ret);
}

void tls_conn_free(TlsConn *c) { tls_conn_cleanup(c); }
