// Stand-ins for tests/ssl_trace_test.c, which links runtime/services/ssl.c without the Nextendo layer it calls
// (runtime/net/tls.c, runtime/net/nextendo_trust.c, runtime/services/bsd.c, runtime/settings.c, runtime/kernel.c). The
// trace test checks the trace stub and the generic stub, so settings_nextendo is off here and none of the TLS stand-ins
// is ever reached. They live in the test, not in ssl.c, so the runtime can never link against a fake by accident.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include "../runtime/net/nextendo_trust.h"
#include "../runtime/net/tls.h"
#include "../runtime/services/bsd.h"

bool settings_nextendo(void) { return false; }
TlsTrust *nextendo_trust_load(char *why, size_t why_size) {
    if (why && why_size) why[0] = 0;
    return NULL;
}
bool bsd_host_socket_take(int guest_fd, intptr_t *host, bool *nonblock) {
    (void)guest_fd, (void)host, (void)nonblock;
    return false;
}
void bsd_host_socket_put(int guest_fd) { (void)guest_fd; }
TlsConn *tls_conn_new(const TlsTrust *t, intptr_t sock, const char *sni, const char *const *alpn, char *why,
                      size_t why_size) {
    (void)t, (void)sock, (void)sni, (void)alpn;
    if (why && why_size) why[0] = 0;
    return NULL;
}
TlsStatus tls_handshake(TlsConn *c) { (void)c; return TLS_ERR_ARG; }
int tls_read(TlsConn *c, void *buf, size_t n) { (void)c, (void)buf, (void)n; return TLS_ERR_ARG; }
int tls_write(TlsConn *c, const void *buf, size_t n) { (void)c, (void)buf, (void)n; return TLS_ERR_ARG; }
size_t tls_pending(const TlsConn *c) { (void)c; return 0; }
const char *tls_alpn(const TlsConn *c) { (void)c; return NULL; }
uint32_t tls_verify_flags(const TlsConn *c) { (void)c; return 0; }
bool tls_peer_cert(const TlsConn *c, const uint8_t **der, size_t *len) {
    (void)c, (void)der, (void)len;
    return false;
}
void tls_close_notify(TlsConn *c) { (void)c; }
void tls_conn_free(TlsConn *c) { (void)c; }

// The core gate and the clock (runtime/kernel.c, runtime/platform.c): only the Nextendo waits use them.
void kernel_ungated_begin(void) {}
void kernel_ungated_end(void) {}
volatile int g_rt_unwind;
uint64_t plat_now_ns(void) {
#ifdef _WIN32
    return (uint64_t)GetTickCount64() * 1000000ull;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}
