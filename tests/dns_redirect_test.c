// Nextendo's DNS redirection (runtime/net/dns_redirect.c; docs/NEXTENDO.md, B1) and what sfdnsres makes of it:
// `make test-dns-redirect`.
//
// The rule table: the four namespaces (the bare domain and any depth), case and the trailing dot, look-alikes refused,
// the NAT rules before the namespaces, the BAAS rewrite. The target names from ODYSSEY_NEXTENDO_HOST /
// ODYSSEY_NEXTENDO_NAT_HOST (the target runs it twice: the defaults and an environment override), the per-IP SNI map
// (last name wins, a full table replaces the oldest), and sfdnsres's answers: with Nextendo on a Nintendo name is
// looked up as its target (the resolver's address for it) but the reply carries the game's own name; with it off the
// lookup is the plain one. Reverse lookups stay plain.
//
// No network: sfdnsres.c is compiled with BSD_TEST_NO_HOST_NETDB, and the host_* resolver below knows only these names.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "host_netdb.h"  // (struct addrinfo and the EAI_* codes, plus the host_* declarations)

#include "../runtime/hle.h"
#include "../runtime/ipc.h"
#include "../runtime/net/dns_redirect.h"

// tests/bsd_test_stubs.c: sfdnsres.c asks the shared setting, which no settings file provides in this test. The DNS
// checks set this flag; the BSD test leaves it false.
extern bool g_test_nextendo;

void test_sfdnsres(Service *s, IpcReq *req, IpcResp *resp);

enum { AF_INET_G = 2 };
enum { EAI_TEST_FAMILY = EAI_FAMILY, EAI_TEST_NONAME = EAI_NONAME, EAI_TEST_SERVICE = EAI_SERVICE };

// The BAAS application host from the integration guide (also in runtime/net/dns_redirect.c).
#define BAAS_HOST "e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com"

// The target names this run expects: the defaults, or the Makefile's --env run's overrides.
static const char *g_want_host = "nex.nextendo.network";
static const char *g_want_nat = "nat.nextendo.network";

static int checks, failures;

static void check(int cond, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void check(int cond, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    checks++;
    fprintf(stdout, "%s ", cond ? "ok  " : "FAIL");
    vfprintf(stdout, fmt, ap);
    fputc('\n', stdout);
    if (!cond) failures++;
    va_end(ap);
}

// ------------------------------------------------------------------ addresses
// The s_addr value whose memory bytes are a.b.c.d: how the resolver stores an address, on either byte order.
static uint32_t ip_of(unsigned a, unsigned b, unsigned c, unsigned d) {
    struct in_addr in;
    uint8_t *p = (uint8_t *)&in.s_addr;
    p[0] = (uint8_t)a, p[1] = (uint8_t)b, p[2] = (uint8_t)c, p[3] = (uint8_t)d;
    return in.s_addr;
}

#define IP_NEX ip_of(192, 0, 2, 10)    // (TEST-NET-1: documentation addresses, never on a real network)
#define IP_NAT ip_of(192, 0, 2, 11)
#define IP_GAME ip_of(192, 0, 2, 55)   // the game name's own address, so a lookup that skipped the target is visible
#define IP_PLAIN ip_of(198, 51, 100, 7)

static const char *ip_text(uint32_t ip, char *out, size_t cap) {
    const uint8_t *p = (const uint8_t *)&ip;
    snprintf(out, cap, "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
    return out;
}

// ------------------------------------------------------------------ the host resolver stand-in
// Case-insensitive, a trailing dot allowed, as the real resolver is and as the rules are.
static bool name_eq(const char *a, const char *b) {
    if (!a || !b) return false;
    size_t n = strlen(a), m = strlen(b);
    if (n && a[n - 1] == '.') n--;
    if (m && b[m - 1] == '.') m--;
    if (n != m) return false;
    for (size_t i = 0; i < n; i++) {
        unsigned char x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x >= 'A' && x <= 'Z') x = (unsigned char)(x + ('a' - 'A'));
        if (y >= 'A' && y <= 'Z') y = (unsigned char)(y + ('a' - 'A'));
        if (x != y) return false;
    }
    return true;
}

// A numeric service, or "http"; -1 otherwise.
static int stub_port(const char *service) {
    if (!service) return 0;
    char *end = NULL;
    long p = strtol(service, &end, 10);
    if (end && !*end && p >= 0 && p <= 65535) return (int)p;
    if (!strcmp(service, "http")) return 80;
    return -1;
}

int host_getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res) {
    *res = NULL;
    if (hints && hints->ai_family == AF_INET6) return EAI_TEST_FAMILY;
    if (!node || !node[0]) return EAI_TEST_NONAME;
    int port = stub_port(service);
    if (port < 0) return EAI_TEST_SERVICE;

    uint32_t ip;
    bool target = false;
    if (name_eq(node, g_want_host) || name_eq(node, "nex.nextendo.network")) ip = IP_NEX, target = true;
    else if (name_eq(node, g_want_nat) || name_eq(node, "nat.nextendo.network")) ip = IP_NAT, target = true;
    else if (name_eq(node, "a.b.nintendo.net")) ip = IP_GAME;
    else if (name_eq(node, "nncs2-abc.nintendo.net")) ip = IP_GAME;
    else if (name_eq(node, "plain.example")) ip = IP_PLAIN;
    else return EAI_TEST_NONAME;

    struct addrinfo *ai = calloc(1, sizeof *ai);
    struct sockaddr_in *sa = calloc(1, sizeof *sa);
    if (!ai || !sa) {
        free(ai);
        free(sa);
        return EAI_MEMORY;
    }
    sa->sin_family = AF_INET;
    sa->sin_port = htons((uint16_t)port);
    sa->sin_addr.s_addr = ip;
    ai->ai_family = AF_INET;
    ai->ai_socktype = hints ? hints->ai_socktype : SOCK_STREAM;
    ai->ai_addr = (struct sockaddr *)sa;
    ai->ai_addrlen = sizeof *sa;
    // A target's canonical name is its own Nextendo name: sfdnsres must replace it with the game's name in the answer.
    if (target) ai->ai_canonname = strdup(node);
    *res = ai;
    return 0;
}

void host_freeaddrinfo(struct addrinfo *res) {
    while (res) {
        struct addrinfo *next = res->ai_next;
        free(res->ai_addr);
        free(res->ai_canonname);
        free(res);
        res = next;
    }
}

int host_getnameinfo(const struct sockaddr *sa, unsigned salen, char *host, unsigned hostlen, char *serv, unsigned servlen,
                     int flags) {
    (void)salen;
    if (!sa) return EAI_FAIL;
    const struct sockaddr_in *in = (const struct sockaddr_in *)sa;
    if (in->sin_family != AF_INET) return EAI_TEST_FAMILY;
    if (flags & NI_NUMERICHOST) {
        char ip[32];
        ip_text(in->sin_addr.s_addr, ip, sizeof ip);
        if (host && hostlen) snprintf(host, hostlen, "%s", ip);
    } else if (in->sin_addr.s_addr == IP_GAME) {
        if (host && hostlen) snprintf(host, hostlen, "a.b.nintendo.net");
    } else {
        return EAI_TEST_NONAME;
    }
    if (serv && servlen) snprintf(serv, servlen, "%u", (unsigned)ntohs(in->sin_port));
    return 0;
}

struct servent *host_getservbyname(const char *name, const char *proto) {
    (void)proto;
    static struct servent se;
    if (strcmp(name, "http")) return NULL;
    se.s_name = "http", se.s_aliases = NULL, se.s_port = htons(80), se.s_proto = "tcp";
    return &se;
}

// ------------------------------------------------------------------ one IPC request (as tests/bsd_test.c)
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

static void in32(Call *c, int32_t v) { memcpy(c->raw + c->req.data_size, &v, 4), c->req.data_size += 4; }
static void in64(Call *c, uint64_t v) { memcpy(c->raw + c->req.data_size, &v, 8), c->req.data_size += 8; }

static void call_run(Call *c, void (*h)(Service *, IpcReq *, IpcResp *)) {
    memset(&c->resp, 0, sizeof c->resp);
    h(NULL, &c->req, &c->resp);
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

// The guest's decoding of the replies, as libnx's resolver.c does it (_resolverDeserializeHostent /
// _resolverDeserializeAddrInfo): the hostent's h_name and addresses, the addrinfo chain's addresses, ports and
// ai_canonname.
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

typedef struct {
    char name[256];
    int naddr;
    uint32_t addr[8];
} HostEnt;

static bool decode_hostent(const uint8_t *buf, size_t size, HostEnt *he) {
    size_t n = strnlen((const char *)buf, size);
    if (n >= size) return false;
    memcpy(he->name, buf, n + 1);
    const uint8_t *p = buf + n + 1;
    uint32_t nalias = be32(p);
    p += 4;
    for (uint32_t i = 0; i < nalias && (size_t)(p - buf) < size; i++) p += strlen((const char *)p) + 1;
    if ((size_t)(p - buf) + 4 > size) return false;
    uint16_t type = (uint16_t)((p[0] << 8) | p[1]), len = (uint16_t)((p[2] << 8) | p[3]);
    p += 4;
    if (type != AF_INET_G || len != 4 || (size_t)(p - buf) + 4 > size) return false;
    uint32_t count = be32(p);
    p += 4;
    if (count > 8 || (size_t)(p - buf) + 4 * count > size) return false;
    he->naddr = (int)count;
    for (uint32_t i = 0; i < count; i++, p += 4) memcpy(&he->addr[i], p, 4);
    return true;
}

typedef struct {
    int n;
    uint32_t addr[8];
    uint16_t port[8];
    char canon[256];  // the first entry's ai_canonname ("" when empty)
} AddrInfos;

static bool decode_addrinfos(const uint8_t *buf, size_t size, AddrInfos *ai) {
    const uint8_t *p = buf;
    ai->n = 0;
    ai->canon[0] = 0;
    while ((size_t)(p - buf) + 4 <= size) {
        uint32_t magic = be32(p);
        if (!magic) return true;
        if ((size_t)(p - buf) + 24 > size || magic != 0xBEEFCAFEu) return false;
        uint32_t family = be32(p + 8), addrlen = be32(p + 20);
        p += 24;
        if ((size_t)(p - buf) + addrlen + 1 > size) return false;
        if (family == AF_INET_G && addrlen == 16) {
            uint16_t port;
            memcpy(&port, p + 2, 2);
            if (ai->n < 8) {
                uint8_t *a = (uint8_t *)&ai->addr[ai->n];
                a[0] = p[7], a[1] = p[6], a[2] = p[5], a[3] = p[4];
                ai->port[ai->n] = ntohs(port);
            }
            ai->n++;
        }
        p += addrlen ? addrlen : 4;
        if (!ai->canon[0]) snprintf(ai->canon, sizeof ai->canon, "%s", (const char *)p);
        p += strlen((const char *)p) + 1;
    }
    return false;
}

// ------------------------------------------------------------------ the calls
typedef struct {
    int32_t h_errno_, errnum;
    uint32_t size;
} HostentRet;

static HostentRet get_host_by_name(const char *name, uint8_t *out, size_t out_size) {
    Call c;
    call_init(&c, 2);  // GetHostByNameRequest
    in32(&c, 0), in32(&c, 0);
    in64(&c, 0);
    c.req.pid = 0x1234;
    c.req.a[0].addr = (uint64_t)(uintptr_t)name, c.req.a[0].size = strlen(name) + 1, c.req.na = 1;
    c.req.b[0].addr = (uint64_t)(uintptr_t)out, c.req.b[0].size = out_size, c.req.nb = 1;
    call_run(&c, test_sfdnsres);
    HostentRet r = {out_i32(&c, 0), out_i32(&c, 4), out_u32(&c, 8)};
    return r;
}

static HostentRet get_host_by_addr(uint32_t ip, uint8_t *out, size_t out_size) {
    uint8_t a[4];
    memcpy(a, &ip, 4);  // (s_addr's bytes: the address in network order)
    Call c;
    call_init(&c, 3);  // GetHostByAddrRequest
    in32(&c, 4), in32(&c, AF_INET_G), in32(&c, 0), in32(&c, 0);
    in64(&c, 0);
    c.req.a[0].addr = (uint64_t)(uintptr_t)a, c.req.a[0].size = 4, c.req.na = 1;
    c.req.b[0].addr = (uint64_t)(uintptr_t)out, c.req.b[0].size = out_size, c.req.nb = 1;
    call_run(&c, test_sfdnsres);
    HostentRet r = {out_i32(&c, 0), out_i32(&c, 4), out_u32(&c, 8)};
    return r;
}

typedef struct {
    int32_t errnum, ret;
    uint32_t size;
} AddrInfoRet;

static AddrInfoRet get_addr_info(const char *node, const char *service, uint8_t *out, size_t out_size) {
    Call c;
    call_init(&c, 6);  // GetAddrInfoRequest
    in32(&c, 0), in32(&c, 0);
    in64(&c, 0);
    c.req.pid = 0x1234;
    c.req.a[0].addr = (uint64_t)(uintptr_t)node, c.req.a[0].size = strlen(node) + 1, c.req.na = 2;
    c.req.a[1].addr = (uint64_t)(uintptr_t)service, c.req.a[1].size = strlen(service) + 1;
    c.req.b[0].addr = (uint64_t)(uintptr_t)out, c.req.b[0].size = out_size, c.req.nb = 1;
    call_run(&c, test_sfdnsres);
    AddrInfoRet r = {out_i32(&c, 0), out_i32(&c, 4), out_u32(&c, 8)};
    return r;
}

// ------------------------------------------------------------------ the checks
static void test_rewrite(void) {
    char buf[256];
    const char *n = "accounts.nintendo.com";
    check(!strcmp(dns_redirect_rewrite(n, buf, sizeof buf), BAAS_HOST), "rewrite accounts.nintendo.com -> BAAS");
    n = "api.accounts.nintendo.com";
    check(!strcmp(dns_redirect_rewrite(n, buf, sizeof buf), BAAS_HOST), "rewrite api.accounts.nintendo.com -> BAAS");
    n = "ACCOUNTS.NINTENDO.COM.";
    check(!strcmp(dns_redirect_rewrite(n, buf, sizeof buf), BAAS_HOST), "rewrite is case-insensitive, trailing dot allowed");
    n = "accounts.nintendo.com.evil";
    check(dns_redirect_rewrite(n, buf, sizeof buf) == n, "look-alike accounts.nintendo.com.evil untouched");
    n = "evil.accounts.nintendo.com";
    check(dns_redirect_rewrite(n, buf, sizeof buf) == n, "look-alike evil.accounts.nintendo.com untouched");
    n = "www.nintendo.net";
    check(dns_redirect_rewrite(n, buf, sizeof buf) == n, "another Nintendo name is not rewritten");
    n = "accounts.nintendo.com";
    check(dns_redirect_rewrite(n, buf, 8) == n, "a buffer too small leaves the name untouched");
    // The rewritten name is a nintendo.com name, so the table then sends it to the normal Nextendo target.
    n = "accounts.nintendo.com";
    check(!strcmp(dns_redirect_target(dns_redirect_rewrite(n, buf, sizeof buf)), g_want_host),
          "the BAAS name is then redirected like any nintendo.com name");
}

static void target_is(const char *name, const char *want) {
    const char *got = dns_redirect_target(name);
    bool ok = want ? got && !strcmp(got, want) : got == NULL;
    check(ok, "target \"%s\" -> %s", name, got ? got : "(real DNS)");
}

static void test_targets(void) {
    target_is("a.b.nintendo.net", g_want_host);       // (the wildcard covers several labels)
    target_is("nintendo.net", g_want_host);           // (the bare domain too)
    target_is("NINTENDO.NET.", g_want_host);          // (case and the root dot)
    target_is("a.Nintendo.Com", g_want_host);
    target_is("nintendowifi.net", g_want_host);
    target_is("a.b.nintendo.co.jp", g_want_host);
    target_is("nintendo.net.evil.example", NULL);     // (look-alikes are never under a namespace)
    target_is("evilnintendo.net", NULL);
    target_is("notnintendo.net", NULL);
    target_is("nintendo.jp", NULL);
    target_is("nintendo.com.evil", NULL);
    target_is("nintendowifi.net.example", NULL);
    target_is("nex.nextendo.network", NULL);          // (the target itself must not be redirected)
    target_is(".nintendo.net", NULL);                 // (an empty label is not a host name)
    target_is("a..nintendo.net", NULL);
    target_is("", NULL);

    target_is("nncs2-abc.s.n.srv.nintendo.net", g_want_nat);
    target_is("NNCS2-ABC.example.com", g_want_nat);   // (the NAT rule is the first label, before the namespaces)
    target_is("xnncs2-abc.nintendo.net", g_want_host);  // (not the first label's start: the namespace rule)
    target_is("g2b309e01-lp1.s.n.srv.nintendo.net", g_want_nat);
    target_is("G2B309E01-LP1.S.N.SRV.NINTENDO.NET.", g_want_nat);
    target_is("g2df33d01-lp1.p.srv.nintendo.net", g_want_nat);
    target_is("g2b309e01-lp1.s.n.srv.nintendo.net.evil", NULL);
}

static void test_sni(void) {
    char name[256];
    // The table wrap: 64 addresses fill it, the 65th replaces the oldest (the first noted).
    for (int i = 0; i < 64; i++) {
        char n[32];
        snprintf(n, sizeof n, "wrap-%d.nintendo.net", i);
        dns_redirect_note(ip_of(203, 0, 113, 1 + i), n);
    }
    dns_redirect_note(ip_of(203, 0, 113, 65), "wrap-64.nintendo.net");
    check(!dns_redirect_sni(ip_of(203, 0, 113, 1), name, sizeof name), "a full table replaced the oldest address");
    check(dns_redirect_sni(ip_of(203, 0, 113, 2), name, sizeof name) && !strcmp(name, "wrap-1.nintendo.net"),
          "the next address is still there: \"%s\"", name);
    check(dns_redirect_sni(ip_of(203, 0, 113, 65), name, sizeof name) && !strcmp(name, "wrap-64.nintendo.net"),
          "the 65th address is in the table: \"%s\"", name);
    check(!dns_redirect_sni(ip_of(203, 0, 113, 99), name, sizeof name), "an address never noted is unknown");

    // Last name wins for the same address.
    dns_redirect_note(IP_GAME, "first.nintendo.net");
    check(dns_redirect_sni(IP_GAME, name, sizeof name) && !strcmp(name, "first.nintendo.net"), "note: \"%s\"", name);
    dns_redirect_note(IP_GAME, "second.nintendo.net");
    check(dns_redirect_sni(IP_GAME, name, sizeof name) && !strcmp(name, "second.nintendo.net"),
          "last name wins: \"%s\"", name);
    char tiny[4];
    check(!dns_redirect_sni(IP_GAME, tiny, sizeof tiny), "a buffer too small answers false");
}

static void test_through_sfdnsres(void) {
    uint8_t out[0x1000];
    HostEnt he;
    AddrInfos ai;
    char name[256];

    // Nextendo on: the game name resolves to the target's address, but every answer's name is the game's own.
    g_test_nextendo = true;
    memset(out, 0, sizeof out);
    HostentRet hr = get_host_by_name("a.b.nintendo.net", out, sizeof out);
    bool ok = hr.h_errno_ == 0 && hr.size && decode_hostent(out, hr.size, &he) && he.naddr >= 1;
    check(ok, "on: GetHostByName a.b.nintendo.net: h_errno %d, %u bytes", hr.h_errno_, hr.size);
    if (ok) {
        char ip[32];
        check(he.addr[0] == IP_NEX, "  address is the target's: %s", ip_text(he.addr[0], ip, sizeof ip));
        check(!strcmp(he.name, "a.b.nintendo.net"), "  the reply's name is the game's own: \"%s\"", he.name);
    }
    check(dns_redirect_sni(IP_NEX, name, sizeof name) && !strcmp(name, "a.b.nintendo.net"),
          "  the SNI map remembers the name for the target's address: \"%s\"", name);

    // The BAAS rewrite before DNS: the name sfdnsres remembers for SNI is the rewritten BAAS application host, because
    // that is the name the system would have resolved.
    memset(out, 0, sizeof out);
    hr = get_host_by_name("accounts.nintendo.com", out, sizeof out);
    ok = hr.h_errno_ == 0 && hr.size && decode_hostent(out, hr.size, &he) && he.naddr >= 1;
    check(ok && he.addr[0] == IP_NEX, "on: GetHostByName accounts.nintendo.com resolves the target (%s)",
          ok ? ip_text(he.addr[0], name, sizeof name) : "-");
    check(ok && !strcmp(he.name, "accounts.nintendo.com"), "  the reply's name is still the game's own: \"%s\"",
          ok ? he.name : "");
    check(dns_redirect_sni(IP_NEX, name, sizeof name) && !strcmp(name, BAAS_HOST),
          "  the SNI map holds the rewritten BAAS name: \"%s\"", name);

    // The NAT host goes to the NAT server.
    memset(out, 0, sizeof out);
    hr = get_host_by_name("nncs2-abc.nintendo.net", out, sizeof out);
    ok = hr.h_errno_ == 0 && hr.size && decode_hostent(out, hr.size, &he) && he.naddr >= 1;
    check(ok && he.addr[0] == IP_NAT, "on: GetHostByName nncs2-abc.nintendo.net -> %s",
          ok ? ip_text(he.addr[0], name, sizeof name) : "-");
    check(ok && !strcmp(he.name, "nncs2-abc.nintendo.net"), "  name: \"%s\"", ok ? he.name : "");

    // GetAddrInfo: the chain's address is the target's, and its ai_canonname is the game's own name.
    memset(out, 0, sizeof out);
    AddrInfoRet ar = get_addr_info("a.b.nintendo.net", "1027", out, sizeof out);
    ok = ar.ret == 0 && ar.size && decode_addrinfos(out, ar.size, &ai) && ai.n >= 1;
    check(ok, "on: GetAddrInfo a.b.nintendo.net 1027: ret %d, %u bytes", ar.ret, ar.size);
    if (ok) {
        char ip[32];
        check(ai.addr[0] == IP_NEX && ai.port[0] == 1027, "  first entry: %s:%u", ip_text(ai.addr[0], ip, sizeof ip),
              ai.port[0]);
        check(!strcmp(ai.canon, "a.b.nintendo.net"), "  ai_canonname is the game's own: \"%s\"", ai.canon);
    }

    // Nextendo off: the same name is the plain lookup (the resolver's own address for it), with no redirection.
    g_test_nextendo = false;
    memset(out, 0, sizeof out);
    hr = get_host_by_name("a.b.nintendo.net", out, sizeof out);
    ok = hr.h_errno_ == 0 && hr.size && decode_hostent(out, hr.size, &he) && he.naddr >= 1;
    check(ok && he.addr[0] == IP_GAME, "off: GetHostByName a.b.nintendo.net -> %s (the plain answer)",
          ok ? ip_text(he.addr[0], name, sizeof name) : "-");
    check(ok && !strcmp(he.name, "a.b.nintendo.net"), "  name: \"%s\"", ok ? he.name : "");
    memset(out, 0, sizeof out);
    ar = get_addr_info("a.b.nintendo.net", "1027", out, sizeof out);
    ok = ar.ret == 0 && ar.size && decode_addrinfos(out, ar.size, &ai) && ai.n >= 1;
    check(ok && ai.addr[0] == IP_GAME && ai.port[0] == 1027, "off: GetAddrInfo -> %s:%u (the plain answer)",
          ok ? ip_text(ai.addr[0], name, sizeof name) : "-", ok ? ai.port[0] : 0);

    // Reverse lookups are unchanged: GetHostByAddr's own forward lookup of the name the host gave is plain even with
    // Nextendo on, and it does not touch the SNI map.
    g_test_nextendo = true;
    memset(out, 0, sizeof out);
    hr = get_host_by_addr(IP_GAME, out, sizeof out);
    ok = hr.h_errno_ == 0 && hr.size && decode_hostent(out, hr.size, &he) && he.naddr >= 1;
    check(ok && he.addr[0] == IP_GAME && !strcmp(he.name, "a.b.nintendo.net"),
          "on: GetHostByAddr %s stays plain: \"%s\" -> %s", ip_text(IP_GAME, name, sizeof name), ok ? he.name : "",
          ok ? ip_text(he.addr[0], name, sizeof name) : "-");
    check(dns_redirect_sni(IP_GAME, name, sizeof name) && !strcmp(name, "second.nintendo.net"),
          "  the reverse lookup left the SNI map alone: \"%s\"", name);

    // A name outside the Nintendo namespaces is a real-DNS lookup even with Nextendo on.
    memset(out, 0, sizeof out);
    hr = get_host_by_name("plain.example", out, sizeof out);
    ok = hr.h_errno_ == 0 && hr.size && decode_hostent(out, hr.size, &he) && he.naddr >= 1;
    check(ok && he.addr[0] == IP_PLAIN && !strcmp(he.name, "plain.example"),
          "on: a non-Nintendo name is untouched: \"%s\" -> %s", ok ? he.name : "",
          ok ? ip_text(he.addr[0], name, sizeof name) : "-");
    check(!dns_redirect_sni(IP_PLAIN, name, sizeof name), "  and it is not in the SNI map");
}

// The default run must not inherit a target override from the shell; the Makefile's --env run must have the two names.
static void clear_env(void) {
#ifdef _WIN32
    _putenv_s("ODYSSEY_NEXTENDO_HOST", "");
    _putenv_s("ODYSSEY_NEXTENDO_NAT_HOST", "");
#else
    unsetenv("ODYSSEY_NEXTENDO_HOST");
    unsetenv("ODYSSEY_NEXTENDO_NAT_HOST");
#endif
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    bool env_run = argc > 1 && !strcmp(argv[1], "--env");
    if (env_run) {
        g_want_host = "nex.test.example";
        g_want_nat = "nat.test.example";
        const char *h = getenv("ODYSSEY_NEXTENDO_HOST"), *n = getenv("ODYSSEY_NEXTENDO_NAT_HOST");
        check(h && !strcmp(h, g_want_host) && n && !strcmp(n, g_want_nat),
              "the Makefile's target-name environment is set");
    } else {
        clear_env();
    }

    test_rewrite();
    test_targets();
    test_sni();
    test_through_sfdnsres();

    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
