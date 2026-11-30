// A TLS client on a host socket, over vendored mbedTLS (third_party/mbedtls, 3.6 LTS). This is the layer the game's
// `ssl` service will sit on for Nextendo Network (docs/NEXTENDO.md, B2): the same on Windows, Linux and macOS, with its
// own trust store - only the caller's pinned roots, never the OS store - and no way to turn verification off.
//
// The socket is the caller's already-connected host socket (a POSIX fd / Windows SOCKET in intptr_t). This layer never
// connects and never closes it: tls_conn_free leaves the socket open for the caller to close.
//
// One connection is used by one thread at a time (mbedTLS contexts are not thread-safe); several connections may share
// one TlsTrust, which is read-only after it is loaded and must outlive every connection made from it.
//
// Blocking and non-blocking sockets both work. On a non-blocking socket tls_handshake, tls_read and tls_write return
// TLS_WANT_READ / TLS_WANT_WRITE when they would block; poll the socket for that direction and call again with the same
// arguments. On a blocking socket they just wait.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TlsTrust TlsTrust;
typedef struct TlsConn TlsConn;

typedef enum {
    // Every status but TLS_OK is negative, so tls_read / tls_write can return a byte count (> 0) or a status in one int.
    TLS_OK = 0,
    TLS_ERR_IO = -1,     // a host socket error, or the connection broke without a TLS alert
    TLS_ERR_VERIFY = -2, // the certificate chain or the host name did not verify (tls_verify_flags says why)
    TLS_ERR_HANDSHAKE = -3, // any other TLS handshake/protocol failure
    TLS_ERR_ARG = -4,
    TLS_WANT_READ = -5,  // a non-blocking socket would block on a read: call again when it is readable
    TLS_WANT_WRITE = -6, // ... on a write: call again when it is writable
    TLS_CLOSED = -7,     // the peer closed the connection (close_notify, or the transport ended)
} TlsStatus;

// A trust store from PEM text holding one or more CA certificates. Every certificate's SHA-256 over its DER must equal
// one of pins[] (32 bytes each) or the load fails, with the reason in why. pins == NULL or npins == 0 always fails:
// there is no unpinned store. NULL on failure (why holds a short reason, never key material).
TlsTrust *tls_trust_from_pem(const char *pem, size_t len, const uint8_t (*pins)[32], int npins, char *why,
                             size_t why_size);
// Every *.pem in dir, as tls_trust_from_pem (same pin rule). The runtime's data files ship next to the executable or
// live in the checkout; runtime/net/nextendo_trust.c finds data/nextendo the runtime's way.
TlsTrust *tls_trust_from_dir(const char *dir, const uint8_t (*pins)[32], int npins, char *why, size_t why_size);
void tls_trust_free(TlsTrust *t);

// A client on an already-connected socket. sni is required: it is the SNI name and the name the server certificate is
// checked against. alpn is a NULL-terminated protocol list, or NULL. The trust store t must outlive the connection.
// NULL on failure (why holds a short reason).
TlsConn *tls_conn_new(const TlsTrust *t, intptr_t sock, const char *sni, const char *const *alpn, char *why,
                      size_t why_size);
TlsStatus tls_handshake(TlsConn *c); // TLS_OK once the handshake is complete; safe to call again

// The number of bytes read (> 0), or a TlsStatus (all negative): TLS_WANT_READ/TLS_WANT_WRITE on a non-blocking
// socket, TLS_CLOSED, or an error.
int tls_read(TlsConn *c, void *buf, size_t n);
int tls_write(TlsConn *c, const void *buf, size_t n); // bytes written, TLS_WANT_*, or a negative TlsStatus
size_t tls_pending(const TlsConn *c);        // decrypted bytes already buffered (a read won't need the socket)
const char *tls_alpn(const TlsConn *c);      // the negotiated protocol, or NULL
uint32_t tls_verify_flags(const TlsConn *c); // mbedTLS X509 flags of the last handshake (0 = good)
// The peer's certificate, DER-encoded, while c is alive. false: no certificate (or a failed handshake).
bool tls_peer_cert(const TlsConn *c, const uint8_t **der, size_t *len);
void tls_close_notify(TlsConn *c); // best effort: sends close_notify; on a non-blocking socket it may stay queued
void tls_conn_free(TlsConn *c);    // frees the TLS state only; the caller still closes its socket

#ifdef __cplusplus
}
#endif
