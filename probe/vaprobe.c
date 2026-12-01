// CI-only diagnostic (never merged): what macOS has around the guest window, and whether it can be reserved.
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static void walk(uint64_t lo, uint64_t hi) {
    mach_vm_address_t a = lo;
    while (a < hi) {
        mach_vm_size_t sz = 0; natural_t depth = 0;
        vm_region_submap_info_data_64_t info; mach_msg_type_number_t cnt = VM_REGION_SUBMAP_INFO_COUNT_64;
        kern_return_t kr = mach_vm_region_recurse(mach_task_self(), &a, &sz, &depth, (vm_region_recurse_info_t)&info, &cnt);
        if (kr != KERN_SUCCESS) { printf("  region walk from %#llx: kr %d (nothing above)\n", (unsigned long long)a, kr); return; }
        if (a >= hi) { printf("  next region at %#llx (above)\n", (unsigned long long)a); return; }
        printf("  region %#llx-%#llx prot %d/%d tag %u\n", (unsigned long long)a, (unsigned long long)(a + sz),
               info.protection, info.max_protection, info.user_tag);
        a += sz;
    }
}
static void try_range(const char *what, uint64_t lo, uint64_t hi) {
    mach_vm_address_t a = lo;
    kern_return_t kr = mach_vm_allocate(mach_task_self(), &a, hi - lo, VM_FLAGS_FIXED);
    printf("%-34s %#llx-%#llx: kr %d %s\n", what, (unsigned long long)lo, (unsigned long long)hi, kr, kr ? mach_error_string(kr) : "ok");
    if (!kr) mach_vm_deallocate(mach_task_self(), lo, hi - lo);
}
int main(void) {
    printf("pid %d page %llu\n", getpid(), (unsigned long long)vm_page_size);
    void *m = malloc(64 << 20); printf("a 64 MB malloc at %p\n", m);
    walk(0x0ull, 0x7400000000ull);
    try_range("upstream window (GUEST_LO..HI)", 0x7000000000ull, 0x7320000000ull);
    try_range("rtld slot (RESERVE_LO..GUEST_LO)", 0x6FFF000000ull, 0x7000000000ull);
    try_range("PR window (RESERVE_LO..HI)", 0x6FFF000000ull, 0x7320000000ull);
    try_range("16 GB at 0x7000000000", 0x7000000000ull, 0x7400000000ull);
    try_range("1 GB at 0x1000000000", 0x1000000000ull, 0x1040000000ull);
    try_range("1 GB at 0x6000000000", 0x6000000000ull, 0x6040000000ull);
    for (uint64_t b = 0x200000000ull; b < 0x1000000000ull; b += 0x100000000ull) { char w[64]; snprintf(w, sizeof w, "16 MB at %#llx", (unsigned long long)(b - 0x1000000)); try_range(w, b - 0x1000000, b); }
    try_range("16 MB at 0xFFF000000", 0xFFF000000ull, 0x1000000000ull);
    try_range("1 GB at 0xF000000000", 0xF000000000ull, 0xF040000000ull);
    mach_vm_address_t top = 0; mach_vm_size_t sz = 0; natural_t d = 0; vm_region_submap_info_data_64_t i; mach_msg_type_number_t c = VM_REGION_SUBMAP_INFO_COUNT_64;
    for (mach_vm_address_t a = 0; mach_vm_region_recurse(mach_task_self(), &a, &sz, &d, (vm_region_recurse_info_t)&i, &c) == KERN_SUCCESS; a += sz) { top = a + sz; c = VM_REGION_SUBMAP_INFO_COUNT_64; d = 0; }
    printf("highest mapped end %#llx\n", (unsigned long long)top);
    return 0;
}
