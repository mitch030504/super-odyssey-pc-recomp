// The guest's own socket, lent to another service (runtime/services/ssl.c drives TLS on it, docs/NEXTENDO.md B2).
// bsd.c keeps the descriptor and the BsdSock; the caller gets the host socket while the guest fd stays the game's.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// A busy reference on the socket behind a guest fd: true with the host socket (a POSIX fd / Windows SOCKET in intptr_t)
// and whether the guest made it non-blocking. Every true needs a bsd_host_socket_put. False: no such fd, or its host
// socket is already gone (a reboot). The reference keeps the BsdSock alive even if the guest closes its fd meanwhile.
bool bsd_host_socket_take(int guest_fd, intptr_t *host, bool *nonblock);
void bsd_host_socket_put(int guest_fd);

#ifdef __cplusplus
}
#endif
