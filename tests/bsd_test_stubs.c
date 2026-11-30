// What bsd.c, sfdnsres.c and runtime/kernel.c (linked for g_rt_unwind) expect from the rest of the runtime, for
// tests/bsd_test.c. No guest thread ever runs here: the core gate, the crash handler, the renderer and IPC do nothing.
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../runtime/hle.h"
#include "../runtime/net/dns_redirect.h"
#include "../runtime/settings.h"

// sfdnsres.c asks the shared Nextendo setting (runtime/settings.c), which these tests do not link. The BSD test leaves
// it off; tests/dns_redirect_test.c drives both paths through g_test_nextendo.
bool g_test_nextendo;
bool settings_nextendo(void) { return g_test_nextendo; }

#ifndef DNS_REDIRECT_REAL
// test-bsd links sfdnsres.c but not runtime/net/dns_redirect.c (which only the DNS test's source list has). Nextendo is
// off in that test, so these are never called; they exist to satisfy the link. The DNS test builds with
// -DDNS_REDIRECT_REAL and links the real module instead.
const char *dns_redirect_rewrite(const char *name, char *buf, size_t cap) {
    (void)buf, (void)cap;
    return name;
}
const char *dns_redirect_target(const char *name) {
    (void)name;
    return NULL;
}
void dns_redirect_note(uint32_t ipv4_net_order, const char *game_name) { (void)ipv4_net_order, (void)game_name; }
bool dns_redirect_sni(uint32_t ipv4_net_order, char *out, size_t cap) {
    (void)ipv4_net_order, (void)out, (void)cap;
    return false;
}
#endif

// (the core gate and the reboot hook call are kernel.c's own: no guest thread runs here, so the gate does nothing and
// the test calls bsd_reboot_stop, the hook's body, directly)

uint64_t plat_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
void plat_sleep_until_ns(uint64_t t) {
    struct timespec ts = {(time_t)(t / 1000000000ull), (long)(t % 1000000000ull)};
    nanosleep(&ts, NULL);
}
void plat_commit(uint64_t addr, uint64_t size) { (void)addr, (void)size; }
const char *plat_symbol(uint64_t pc, uint64_t *offset) { (void)pc, *offset = 0; return NULL; }
void plat_print_backtrace(void) {}

void rt_fatal_trace(void) {
    fprintf(stderr, "FATAL in the BSD test\n");
    _Exit(2);
}
void rt_print_guest_chain(const Cpu *c) { (void)c; }
void crash_handler_install(void) {}

void guest_call(Cpu *c, uint64_t addr) { (void)c, (void)addr; }
int ipc_handle_request(Cpu *c, uint32_t handle) { (void)c, (void)handle; return 0; }
uint32_t ipc_connect_named_port(const char *name) { (void)name; return 0; }

// (kernel.c's other links: the frame count, sampling, the VSync event, the renderer's heap and exit, and a code mod's
// side of svc 0x73-0x75 and the memory map - nothing of it loads here)
volatile int g_fnprof;
Module g_modules[5];
int g_nmodules;
uint64_t renderer_present_count(void) { return 0; }
Module *loader_module(const char *name) { (void)name; return NULL; }
int plat_protect(uint64_t addr, uint64_t size, int prot) { (void)addr, (void)size, (void)prot; return 0; }
bool rtld_on(void) { return false; }
bool rtld_alias_source(uint64_t addr, uint64_t size, uint64_t src) { (void)addr, (void)size, (void)src; return false; }
bool rtld_alias_unmap(uint64_t addr, uint64_t size) { (void)addr, (void)size; return false; }
int rtld_alias_count(void) { return 0; }
bool rtld_alias_at(int i, uint64_t *addr, uint64_t *size, uint64_t *src) {
    (void)i, (void)addr, (void)size, (void)src;
    return false;
}
bool loader_rtld_image(uint64_t *base, uint64_t *size, uint64_t *text_off, uint64_t *text_size, uint64_t *ro_off,
                       uint64_t *ro_size, uint64_t *data_off, uint64_t *data_size) {
    (void)base, (void)size, (void)text_off, (void)text_size, (void)ro_off, (void)ro_size, (void)data_off, (void)data_size;
    return false;
}

void sampler_main_thread(void *arg) { (void)arg; }
uint32_t vi_vsync_handle(void) { return 0; }
void backend_prepare_guest_heap(void) {}
void vk_exit_now(void) { _Exit(3); }
// (kernel.c's code-mod aliases: never reached without a code mod)
bool plat_alias(uint64_t dst, uint64_t src, uint64_t size) { (void)dst, (void)src, (void)size; return false; }
bool plat_unalias(uint64_t dst, uint64_t size) { (void)dst, (void)size; return false; }
Module *loader_rtld_module(void) { return NULL; }
