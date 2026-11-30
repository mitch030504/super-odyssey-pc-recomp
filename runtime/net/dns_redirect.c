// Nextendo Network's DNS rules (docs/NEXTENDO.md, B1), written from the integration guide's quotes: redirect the whole
// Nintendo namespace to the Nextendo server names, send the NAT hosts to the NAT server, and rewrite the two account
// host names to the BAAS application host before DNS. The guide says to resolve the two server names at run time, so
// they are read once from the environment and never baked into a packet.
//
// The rules match whole labels only: `nintendo.net.evil.example` and `evilnintendo.net` are not Nintendo names, and a
// name with an empty label is not a host name. The SNI map remembers the effective (post-rewrite) name per address,
// because the rewrite happens before DNS: that is the name a TLS connection to the address must present.
#include "dns_redirect.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The BAAS application host from the guide: the account host names are rewritten to it before the rule table runs.
#define BAAS_HOST "e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com"

// The two exact NAT hosts the guide names (Mario Kart 8 Deluxe's NEX server and Splatoon 2's Pia host).
static const char *const NAT_EXACT[] = {
    "g2b309e01-lp1.s.n.srv.nintendo.net",
    "g2df33d01-lp1.p.srv.nintendo.net",
};

// The four Nintendo namespaces: the domain itself and anything under it.
static const char *const NAMESPACES[] = {
    "nintendo.net",
    "nintendo.com",
    "nintendowifi.net",
    "nintendo.co.jp",
};

// ------------------------------------------------------------------ names
// The name in lower case without its optional trailing dot, into out. False: NULL, empty, too long, or not a host name
// (an empty label: ".nintendo.net", "a..nintendo.net" - neither is under a namespace).
static bool name_norm(const char *name, char *out, size_t cap) {
    if (!name || !*name) return false;
    size_t n = strlen(name);
    if (name[n - 1] == '.') n--;  // (the root dot of a fully qualified name)
    if (n == 0 || n >= cap) return false;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c == '.' && (i == 0 || i + 1 == n || name[i + 1] == '.')) return false;
        out[i] = c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : (char)c;
    }
    out[n] = 0;
    return true;
}

// The name equals the lower-case literal, ignoring case and a trailing dot. For the rewrite's two names, which are
// checked before any buffer is made.
static bool name_is(const char *name, const char *lit) {
    if (!name) return false;
    size_t n = strlen(name);
    if (n && name[n - 1] == '.') n--;
    size_t m = strlen(lit);
    if (n != m) return false;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c != (unsigned char)lit[i]) return false;
    }
    return true;
}

// `n` (already normalised) is the domain itself or a name under it: the dot before the domain is part of the rule, so
// "notnintendo.net" and "evilnintendo.net" are not under "nintendo.net".
static bool under_domain(const char *n, const char *domain) {
    size_t nl = strlen(n), dl = strlen(domain);
    if (nl == dl) return memcmp(n, domain, dl) == 0;
    if (nl < dl + 1) return false;
    return n[nl - dl - 1] == '.' && memcmp(n + nl - dl, domain, dl) == 0;
}

// ------------------------------------------------------------------ the target names
// Read once from the environment (the guide: the servers can move, so resolve them at run time). Empty counts as unset.
static pthread_once_t g_targets_once = PTHREAD_ONCE_INIT;
static const char *g_target, *g_nat_target;

static void read_targets(void) {
    const char *h = getenv("ODYSSEY_NEXTENDO_HOST");
    const char *n = getenv("ODYSSEY_NEXTENDO_NAT_HOST");
    g_target = h && *h ? h : "nex.nextendo.network";
    g_nat_target = n && *n ? n : "nat.nextendo.network";
}

static const char *nextendo_target(void) {
    pthread_once(&g_targets_once, read_targets);
    return g_target;
}

static const char *nextendo_nat_target(void) {
    pthread_once(&g_targets_once, read_targets);
    return g_nat_target;
}

// ------------------------------------------------------------------ the rules
const char *dns_redirect_rewrite(const char *name, char *buf, size_t cap) {
    if (!name_is(name, "accounts.nintendo.com") && !name_is(name, "api.accounts.nintendo.com")) return name;
    size_t need = sizeof BAAS_HOST;  // (the literal includes its NUL)
    if (!buf || cap < need) return name;
    memcpy(buf, BAAS_HOST, need);
    return buf;
}

const char *dns_redirect_target(const char *name) {
    char n[256];
    if (!name_norm(name, n, sizeof n)) return NULL;

    // NAT first: these names are also under nintendo.net, so a namespace check first would send them to the wrong server.
    if (strncmp(n, "nncs2-", 6) == 0) return nextendo_nat_target();  // (the prefix is the whole first label's start)
    for (size_t i = 0; i < sizeof NAT_EXACT / sizeof NAT_EXACT[0]; i++)
        if (strcmp(n, NAT_EXACT[i]) == 0) return nextendo_nat_target();

    for (size_t i = 0; i < sizeof NAMESPACES / sizeof NAMESPACES[0]; i++)
        if (under_domain(n, NAMESPACES[i])) return nextendo_target();
    return NULL;
}

// ------------------------------------------------------------------ the SNI map
// A fixed table: the number of addresses a game talks to in one session is small, and a bounded table cannot grow with
// a hostile resolver. The least recently noted entry is the one replaced when it is full.
enum { SNI_ENTRIES = 64, SNI_NAME = 256 };
typedef struct {
    uint32_t ip;              // network order, as sin_addr.s_addr holds it
    char name[SNI_NAME];
    uint64_t seen;            // the note's order: the smallest is the oldest
} SniEntry;

static SniEntry g_sni[SNI_ENTRIES];
static unsigned g_sni_used;
static uint64_t g_sni_tick;
static pthread_mutex_t g_sni_lock = PTHREAD_MUTEX_INITIALIZER;

void dns_redirect_note(uint32_t ipv4_net_order, const char *game_name) {
    if (!game_name || !game_name[0]) return;  // (nothing to present)
    pthread_mutex_lock(&g_sni_lock);
    SniEntry *slot = NULL;
    for (unsigned i = 0; i < g_sni_used; i++) {
        if (g_sni[i].ip == ipv4_net_order) {
            slot = &g_sni[i];
            break;
        }
    }
    if (!slot) {
        if (g_sni_used < SNI_ENTRIES) {
            slot = &g_sni[g_sni_used++];
        } else {
            slot = &g_sni[0];
            for (unsigned i = 1; i < SNI_ENTRIES; i++)
                if (g_sni[i].seen < slot->seen) slot = &g_sni[i];
        }
        slot->ip = ipv4_net_order;
    }
    snprintf(slot->name, sizeof slot->name, "%s", game_name);  // (a DNS name is at most 253 bytes)
    slot->seen = ++g_sni_tick;
    pthread_mutex_unlock(&g_sni_lock);
}

bool dns_redirect_sni(uint32_t ipv4_net_order, char *out, size_t cap) {
    if (out && cap) out[0] = 0;
    bool found = false;
    pthread_mutex_lock(&g_sni_lock);
    for (unsigned i = 0; i < g_sni_used; i++) {
        if (g_sni[i].ip != ipv4_net_order) continue;
        size_t n = strlen(g_sni[i].name) + 1;
        if (out && cap >= n) {
            memcpy(out, g_sni[i].name, n);
            found = true;
        }
        break;
    }
    pthread_mutex_unlock(&g_sni_lock);
    return found;
}
