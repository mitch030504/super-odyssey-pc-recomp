// The acc service's one hook to the Nextendo client (runtime/services/acc.c; docs/NEXTENDO.md, B4).
//
// The Nextendo account code (runtime/net/nextendo.c, another worker) registers a provider that hands over the current
// game token (nx2, opaque, NUL-terminated in nx2) and its pid. acc uses it only while settings_nextendo() is on; with
// no provider, the provider returns false, or Nextendo off, every command is the vanilla answer it always was.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../ipc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Fills nx2 (cap bytes, NUL-terminated) and pid and returns true when a game token is available. False = none (offline,
// signed out): acc stays vanilla. The provider must never write more than cap bytes and must not log the token.
typedef bool (*AccTokenProvider)(char *nx2, size_t cap, uint64_t *pid);

void acc_set_token_provider(AccTokenProvider fn);

// The game's installed display version ("1.4.1"), from ODYSSEY_GAME_DISPLAY_VERSION (tests), else the 0x10-byte string
// at 0x3060 in <data root>/extracted/control.nacp. NULL when it is unknown: then no id_token is made (never a guess).
const char *acc_game_display_version(void);

// The account module's "no id_token could be made" result (this client's own description, not a Nintendo code).
#define ACC_NO_ID_TOKEN ((uint32_t)(124u | (100u << 9)))

// Tests drive the handlers directly (tests/acc_idtoken_test.c), as tests/ssl_trace_test.c drives ssl.
void acc_test_u0(Service *s, IpcReq *req, IpcResp *resp);
void acc_test_manager(Service *s, IpcReq *req, IpcResp *resp);

#ifdef __cplusplus
}
#endif
