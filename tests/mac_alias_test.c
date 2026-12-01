// macOS guest window: the shared pages and their aliases a code mod's LibHakkun writes the game's code through
// (runtime/platform/macos.c: platform.h's plat_reserve_guest, plat_commit, plat_share, plat_alias, plat_unalias,
// plat_reset_guest). Standalone: no game, no SDL, the real memory code.
//
// Build and run on a macOS host natively (the CI's Apple Silicon runner: 16 KB pages):
//   clang -O1 -g -std=gnu11 -Wall -Iruntime -Iruntime/nvn -o build/mac_alias_test tests/mac_alias_test.c runtime/platform/macos.c
//   build/mac_alias_test
// (`make test-mac-native` builds and runs it.)
#include <mach/mach.h>  // (vm_page_size: 16 KB on Apple Silicon, 4 KB on Intel Macs)
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "platform.h"

extern vm_size_t vm_page_size;  // (<mach/vm_page_size.h>: the VM's page, not a hardware one)

// rt.h's layout (the real places), without its generated-code headers.
enum {
    TEST_GUEST_RESERVE_LO = 0x6FFF000000ull,  // GUEST_RESERVE_LO (the window starts at the code mod's rtld slot)
    TEST_GUEST_HI = 0x7320000000ull,          // GUEST_HI
    TEST_GUEST_LO = 0x7000000000ull,          // GUEST_LO (main starts here; the rtld slot is below it)
    TEST_MAIN_BASE = 0x7000000000ull,         // MAIN_BASE
    TEST_ALIAS_BASE = 0x7100000000ull,        // ALIAS_BASE (the code mod's aliases)
};

// macos.c's crash-report hooks (runtime/dispatch.c in the game): a fault here is a test failure, not a crash report.
bool rt_fault_watch(uint64_t fault_addr, uint64_t host_pc) {
    (void)fault_addr, (void)host_pc;
    return false;
}
void rt_fault_report(const char *what, uint64_t fault_addr, uint64_t host_pc, uint64_t host_lr) {
    fprintf(stderr, "FAIL  a fault at %#llx (pc %#llx, lr %#llx): %s\n", (unsigned long long)fault_addr,
            (unsigned long long)host_pc, (unsigned long long)host_lr, what);
    exit(1);
}

static int g_checks, g_failed;
static void check(bool ok, const char *what) {
    g_checks++;
    if (!ok) g_failed++;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static void check64(uint64_t got, uint64_t want, const char *what) {
    g_checks++;
    bool ok = got == want;
    if (!ok) g_failed++;
    printf("%s  %s (%#llx, want %#llx)\n", ok ? "ok  " : "FAIL", what, (unsigned long long)got, (unsigned long long)want);
}

static uint8_t rd(uint64_t a) { return *(volatile uint8_t *)(uintptr_t)a; }
static void wr(uint64_t a, uint8_t v) { *(volatile uint8_t *)(uintptr_t)a = v; }

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    const uint64_t page = (uint64_t)vm_page_size;
    printf("page size: %llu bytes\n", (unsigned long long)page);
    const uint64_t SHARE = TEST_MAIN_BASE;  // a module's address
    const uint64_t SIZE = 0x300000;         // 3 MB
    const uint64_t DST = TEST_ALIAS_BASE;   // page-congruent with MAIN_BASE (both are at offset 0 in their pages)

    check(plat_reserve_guest(TEST_GUEST_RESERVE_LO, TEST_GUEST_HI), "reserve the guest window");

    // A private 3 MB commit at a module's place, as the loader makes before a module's code is copied in.
    plat_commit(SHARE, SIZE);
    check64(rd(SHARE), 0, "committed memory reads back zero");

    // Shared pages, then the same pages at another address: a write at one is at the other.
    check(plat_share(SHARE, SIZE), "plat_share at a module's address");
    check64(rd(SHARE), 0, "the shared pages are zero");
    wr(SHARE + 0x1234, 0x5a);
    wr(SHARE + 0x200000, 0xa5);
    check64(rd(SHARE + 0x1234), 0x5a, "a write at a non-zero page offset (0x1234)");
    check(plat_alias(DST, SHARE, SIZE), "plat_alias at a page-congruent address");
    check64(rd(DST + 0x1234), 0x5a, "the alias sees the original's write");
    check64(rd(DST + 0x200000), 0xa5, "the alias sees a write 2 MB in");
    wr(DST + 0x200005, 0x3c);
    check64(rd(SHARE + 0x200005), 0x3c, "a write through the alias is the original's");
    wr(SHARE + 0x3001, 0xc3);
    check64(rd(DST + 0x3001), 0xc3, "and back the other way");

    // An alias has to be at the same offset in its page as its source (the official builds' aliases aren't: the OS rule,
    // runtime/codemod.c codemod_runs_on, keeps them from loading).
    check(!plat_alias(TEST_ALIAS_BASE + 0x100000 + page / 2, SHARE, 0x1000),
          "an alias at a non-page-congruent address is refused");

    // Gone again: the window's own pages there, and a private write is no longer the original's.
    check(plat_unalias(DST, SIZE), "plat_unalias");
    wr(DST + 0x1234, 0x99);
    check64(rd(SHARE + 0x1234), 0x5a, "after the unalias a write there isn't the original's");
    check64(rd(DST + 0x1234), 0x99, "and the pages there are the window's own");
    check64(rd(DST + 0x1000), 0, "fresh pages where the alias was read zero");

    // A congruent address whose offset in its page isn't zero: the pages below it are the source's too (LibHakkun maps
    // segments at their own addresses, which aren't all page-aligned on a 16 KB machine).
    const uint64_t OFF = page / 2, LOW_DST = TEST_ALIAS_BASE + 0x100000 + OFF, LOW_SRC = SHARE + OFF;
    check(plat_alias(LOW_DST, LOW_SRC, 0x1000), "plat_alias at a non-zero page offset");
    wr(LOW_DST + 0x10, 0x66);
    check64(rd(LOW_SRC + 0x10), 0x66, "a write through it is the source's");
    check(plat_unalias(LOW_DST, 0x1000), "plat_unalias of the non-zero-offset alias");

    // The in-place reboot: every page of the guest's window back to fresh zero pages, and the aliases are gone with them.
    check(plat_alias(DST, SHARE, SIZE), "an alias before the reboot");
    check64(rd(DST + 0x3001), 0xc3, "it is the source's");
    check(plat_reset_guest(TEST_GUEST_LO, TEST_GUEST_HI), "plat_reset_guest");
    check64(rd(SHARE), 0, "after the reset the window's first touch reads zero");
    check64(rd(DST + 0x1234), 0, "and where the alias was, the window's own fresh pages");
    wr(DST + 0x1234, 0x21);
    check64(rd(SHARE + 0x1234), 0, "a write there isn't the old source's");
    wr(SHARE + 0x1234, 0x11);
    check64(rd(DST + 0x1234), 0x21, "and back the other way, the alias is gone");

    // A fresh share and alias after the reset, as the next boot makes them.
    check(plat_share(SHARE, SIZE), "a fresh share after the reset");
    wr(SHARE + 0x2fffff, 0x22);
    check64(rd(SHARE + 0x2fffff), 0x22, "its last byte is writable");
    check(plat_alias(DST, SHARE, SIZE), "and a fresh alias after the reset");
    check64(rd(DST + 0x2fffff), 0x22, "which sees it");
    check(plat_unalias(DST, SIZE), "and goes again");

    printf("\n%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
