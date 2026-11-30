// Nextendo Network's DNS redirection (docs/NEXTENDO.md, B1): the name rules and the per-address map the TLS layer asks
// for SNI. Only the caller decides whether it is on (settings_nextendo()); this layer is just the rules, so the same
// functions can be checked by tests/dns_redirect_test.c without a settings file or a name server.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The BAAS rewrite, applied before the rule table (the integration guide: "Before DNS, the system rewrites ..."):
// accounts.nintendo.com and api.accounts.nintendo.com become the BAAS application host. Case-insensitive, a trailing
// dot allowed. Returns buf when rewritten, else name. A buf too small for the host name leaves name unchanged: a
// truncated host name is worse than no rewrite.
const char *dns_redirect_rewrite(const char *name, char *buf, size_t cap);

// The Nextendo host name a game name goes to, or NULL (resolve the game's own name on the host, as vanilla). Case-
// insensitive, a trailing dot allowed. The NAT rules come first: a first label starting with "nncs2-", and the two exact
// NAT hosts the guide lists. Then the four Nintendo namespaces: a name equal to the domain itself or under it with any
// number of labels. Look-alikes (nintendo.net.evil.example, evilnintendo.net) never match. The targets are read once:
// ODYSSEY_NEXTENDO_HOST (default nex.nextendo.network), ODYSSEY_NEXTENDO_NAT_HOST (default nat.nextendo.network).
const char *dns_redirect_target(const char *name);

// The per-IPv4 "last host name resolved to this address" map for SNI (the guide: a game that opens TLS to an address
// without a host name sends the last name resolved there). ipv4_net_order is the address as the resolver gives it
// (sin_addr.s_addr). The newest name for an address wins; a full table replaces its least recently noted entry.
// Thread-safe; the name is copied.
void dns_redirect_note(uint32_t ipv4_net_order, const char *game_name);

// The last name noted for that address, copied into out (NUL-terminated). False: no such address, or out is too small.
bool dns_redirect_sni(uint32_t ipv4_net_order, char *out, size_t cap);
