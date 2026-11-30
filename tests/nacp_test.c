// The display version in the game's control.nacp (runtime/nxpkg.c nacp_display_version): the 0x10-byte field at 0x3060
// that Nextendo's game server checks. Run: make test-nacp. No game files: made-up buffers only.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nxpkg.h"

#define NACP_SIZE 0x4000
#define VERSION_OFF 0x3060

static uint8_t *blank_nacp(void) {
    uint8_t *n = calloc(1, NACP_SIZE);
    assert(n);
    return n;
}

// "1.4.1", NUL-terminated in the middle of the field
static void test_plain(void) {
    uint8_t *n = blank_nacp();
    char out[17];
    memcpy(n + VERSION_OFF, "1.4.1", 5);
    assert(!strcmp(nacp_display_version(n, NACP_SIZE, out), "1.4.1"));
    free(n);
}

// the field's full 16 bytes used, with no NUL: all of them are the version, and out still ends
static void test_full_field(void) {
    uint8_t *n = blank_nacp();
    char out[17], want[17] = "1.4.1-0123456789";
    memcpy(n + VERSION_OFF, want, 16);
    const char *v = nacp_display_version(n, NACP_SIZE, out);
    assert(v == out && strlen(v) == 16 && !memcmp(v, want, 16));
    free(n);
}

// spaces pad the field: they are not part of the version
static void test_padding(void) {
    uint8_t *n = blank_nacp();
    char out[17];
    memcpy(n + VERSION_OFF, "1.4.1   ", 8);
    assert(!strcmp(nacp_display_version(n, NACP_SIZE, out), "1.4.1"));
    free(n);
}

// an all-zero field is no version at all
static void test_empty(void) {
    uint8_t *n = blank_nacp();
    char out[17];
    assert(nacp_display_version(n, NACP_SIZE, out) == NULL);
    free(n);
}

// a byte outside printable ASCII: refuse rather than report a wrong version
static void test_non_ascii(void) {
    uint8_t *n = blank_nacp();
    char out[17];
    memcpy(n + VERSION_OFF, "1.4.1", 5);
    n[VERSION_OFF + 5] = 0xE9;
    assert(nacp_display_version(n, NACP_SIZE, out) == NULL);
    free(n);
}

// a buffer that ends before the field's last byte
static void test_short(void) {
    uint8_t *n = blank_nacp();
    char out[17];
    memcpy(n + VERSION_OFF, "1.4.1", 5);
    assert(nacp_display_version(n, VERSION_OFF + 15, out) == NULL);
    assert(nacp_display_version(n, 0, out) == NULL);
    free(n);
}

int main(void) {
    test_plain();
    test_full_field();
    test_padding();
    test_empty();
    test_non_ascii();
    test_short();
    puts("nacp: ok");
    return 0;
}
