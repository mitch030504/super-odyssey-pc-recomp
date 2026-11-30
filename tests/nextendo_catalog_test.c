// Nextendo's signed catalog (runtime/net/nextendo_catalog.c) and the curl config builder (runtime/net/https.c).
// Everything except the real catalog fixture is made here at run time: a throwaway Ed25519 key with Monocypher, a
// little catalog payload for every refusal, and the exact curl config text. No network is used; the real envelope in
// tests/data was fetched once by hand (the brief's only allowed download besides Monocypher).
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "monocypher-ed25519.h"
#include "monocypher.h"

#include "../runtime/net/https.h"
#include "../runtime/net/nextendo_catalog.h"
#include "../runtime/paths.h"

// The catalog code asks for the data root only when it refreshes; these tests never fetch. The stub keeps the link
// free of runtime/paths.c (and of SDL).
static char g_root[512] = "/tmp";
const char *rt_data_root(void) { return g_root; }

// ------------------------------------------------------------------ test harness
static int checks, failures;

static void check(int cond, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void check(int cond, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    checks++;
    if (cond) {
        fputs("PASS ", stdout);
    } else {
        failures++;
        fputs("FAIL ", stdout);
    }
    vprintf(fmt, ap);
    putchar('\n');
    va_end(ap);
}

// ------------------------------------------------------------------ base64 for the fixtures
static void b64_encode(const uint8_t *in, size_t n, char *out) {
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < n) v |= (uint32_t)in[i + 1] << 8;
        if (i + 2 < n) v |= in[i + 2];
        out[o++] = t[(v >> 18) & 63];
        out[o++] = t[(v >> 12) & 63];
        out[o++] = i + 1 < n ? t[(v >> 6) & 63] : '=';
        out[o++] = i + 2 < n ? t[v & 63] : '=';
    }
    out[o] = 0;
}

static bool b64_decode(const char *s, uint8_t *out, size_t cap, size_t *outlen) {
    int q[4], qn = 0;
    size_t o = 0;
    for (size_t i = 0; s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        int v;
        if (c == '=') {
            v = -1;
        } else if (c >= 'A' && c <= 'Z') {
            v = c - 'A';
        } else if (c >= 'a' && c <= 'z') {
            v = c - 'a' + 26;
        } else if (c >= '0' && c <= '9') {
            v = c - '0' + 52;
        } else if (c == '+') {
            v = 62;
        } else if (c == '/') {
            v = 63;
        } else {
            return false;
        }
        q[qn++] = v;
        if (qn == 4) {
            if (q[0] < 0 || q[1] < 0) return false;
            if (o >= cap) return false;
            out[o++] = (uint8_t)((q[0] << 2) | (q[1] >> 4));
            if (q[2] >= 0) {
                if (o >= cap) return false;
                out[o++] = (uint8_t)((q[1] << 4) | (q[2] >> 2));
                if (q[3] >= 0) {
                    if (o >= cap) return false;
                    out[o++] = (uint8_t)((q[2] << 6) | q[3]);
                }
            }
            qn = 0;
        }
    }
    *outlen = o;
    return true;
}

// ISO 8601 UTC to Unix seconds, without timegm (the test target also builds on Windows).
static int64_t days_from_civil_test(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}
static int64_t iso_to_unix(int y, int mo, int d, int h, int mi, int se) {
    return days_from_civil_test(y, (unsigned)mo, (unsigned)d) * 86400 + h * 3600 + mi * 60 + se;
}

// ------------------------------------------------------------------ catalog fixtures
static void make_payload(char *out, size_t cap, const char *doc, long long revision, const char *expires,
                         const char *title, const char *name, const char *enabled, const char *policy,
                         const char *accepted_json, const char *recommended) {
    snprintf(out, cap,
             "{\"document_type\":\"%s\",\"revision\":%lld,\"expires_at\":\"%s\",\"games\":["
             "{\"title_ids\":[\"%s\"],\"name\":\"%s\",\"enabled\":%s,\"required_capabilities\":[\"versions.exact.v1\"],"
             "\"versions\":{\"policy\":\"%s\",\"accepted\":[%s],\"recommended\":\"%s\"}}]}",
             doc, revision, expires, title, name, enabled, policy, accepted_json, recommended);
}

static void make_envelope(char *out, size_t cap, const char *key_id, const char *payload, const uint8_t *sig,
                          size_t siglen) {
    char p64[8192], s64[512];
    b64_encode((const uint8_t *)payload, strlen(payload), p64);
    b64_encode(sig, siglen, s64);
    snprintf(out, cap, "{\"key_id\":\"%s\",\"payload\":\"%s\",\"signature\":\"%s\"}", key_id, p64, s64);
}

static void sign_text(const uint8_t secret[64], const char *text, uint8_t sig[64]) {
    crypto_ed25519_sign(sig, secret, (const uint8_t *)text, strlen(text));
}

static void refuse(const char *what, const char *json, int64_t now, const uint8_t pk[32]) {
    Catalog c;
    char why[256] = {0};
    bool ok = catalog_parse_verify(json, strlen(json), now, pk, &c, why, sizeof why);
    check(!ok && why[0], "%s refused with a reason (%s)", what, why[0] ? why : "none");
}

// ------------------------------------------------------------------ the tests
static void test_good_and_versions(const uint8_t secret[64], const uint8_t pk[32]) {
    char payload[2048], envelope[8192];
    uint8_t sig[64];
    const int64_t now = 1893456000 - 86400;  // 2029-12-31; the payload expires 2030-01-01
    make_payload(payload, sizeof payload, "game_catalog", 7, "2030-01-01T00:00:00Z", "0100000000010000",
                 "Super Mario Odyssey", "true", "exact", "\"1.4.1\"", "1.4.1");
    sign_text(secret, payload, sig);
    make_envelope(envelope, sizeof envelope, "catalog-key-1", payload, sig, sizeof sig);

    Catalog c;
    char why[256] = {0};
    bool ok = catalog_parse_verify(envelope, strlen(envelope), now, pk, &c, why, sizeof why);
    check(ok, "good envelope accepted (%s)", why);
    check(ok && c.ngames == 1 && c.revision == 7 && c.expires_at == 1893456000,
          "payload fields parsed (games %d, revision %lld, expires %lld)", c.ngames, (long long)c.revision,
          (long long)c.expires_at);
    check(ok && !strcmp(c.document_type, "game_catalog"), "document_type is game_catalog");
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4.1") == CATALOG_ACCEPTED, "1.4.1 accepted");
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4.1.0") == CATALOG_ACCEPTED, "1.4.1.0 equals 1.4.1");
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4.1.0.0") == CATALOG_ACCEPTED,
          "1.4.1.0.0 equals 1.4.1");
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4.0") == CATALOG_WRONG_VERSION, "1.4.0 refused");
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4.10") == CATALOG_WRONG_VERSION, "1.4.10 refused");
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4") == CATALOG_WRONG_VERSION, "1.4 refused");
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4.1extra") == CATALOG_WRONG_VERSION,
          "1.4.1extra refused");
    check(ok && catalog_check_game(&c, "0100000000010001", "1.4.1") == CATALOG_NOT_LISTED, "unknown title not listed");
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4.1") == CATALOG_ACCEPTED &&
              catalog_find_game(&c, "0100000000010000") != NULL,
          "the game can be found again");
    char accepted[128] = {0};
    catalog_accepted_text(catalog_find_game(&c, "0100000000010000"), accepted, sizeof accepted);
    check(!strcmp(accepted, "1.4.1"), "accepted text is 1.4.1 (%s)", accepted);

    // A second, disabled entry for the same title: disabled wins over the version.
    make_payload(payload, sizeof payload, "game_catalog", 7, "2030-01-01T00:00:00Z", "0100000000010000",
                 "Super Mario Odyssey", "false", "exact", "\"1.4.1\"", "1.4.1");
    sign_text(secret, payload, sig);
    make_envelope(envelope, sizeof envelope, "catalog-key-1", payload, sig, sizeof sig);
    ok = catalog_parse_verify(envelope, strlen(envelope), now, pk, &c, why, sizeof why);
    check(ok && catalog_check_game(&c, "0100000000010000", "1.4.1") == CATALOG_DISABLED, "disabled title refused");

    // expires_at as Unix seconds, both a JSON number and a string (the guide allows either; the real one is ISO).
    snprintf(payload, sizeof payload,
             "{\"document_type\":\"game_catalog\",\"revision\":1,\"expires_at\":1893456000,\"games\":[]}");
    sign_text(secret, payload, sig);
    make_envelope(envelope, sizeof envelope, "catalog-key-1", payload, sig, sizeof sig);
    ok = catalog_parse_verify(envelope, strlen(envelope), 1893455999, pk, &c, why, sizeof why);
    check(ok && c.expires_at == 1893456000, "expires_at as a Unix number parses");
    snprintf(payload, sizeof payload,
             "{\"document_type\":\"game_catalog\",\"revision\":1,\"expires_at\":\"1893456000\",\"games\":[]}");
    sign_text(secret, payload, sig);
    make_envelope(envelope, sizeof envelope, "catalog-key-1", payload, sig, sizeof sig);
    ok = catalog_parse_verify(envelope, strlen(envelope), 1893455999, pk, &c, why, sizeof why);
    check(ok && c.expires_at == 1893456000, "expires_at as a Unix string parses");
}

static void test_refusals(const uint8_t secret[64], const uint8_t pk[32]) {
    char payload[2048], envelope[8192], other[8192];
    uint8_t sig[64], flipped[64];
    const int64_t now = 1893456000 - 86400;
    make_payload(payload, sizeof payload, "game_catalog", 7, "2030-01-01T00:00:00Z", "0100000000010000",
                 "Super Mario Odyssey", "true", "exact", "\"1.4.1\"", "1.4.1");
    sign_text(secret, payload, sig);
    make_envelope(envelope, sizeof envelope, "catalog-key-1", payload, sig, sizeof sig);

    // One payload byte changed after signing.
    char mutated[2048];
    snprintf(mutated, sizeof mutated, "%s", payload);
    mutated[12] ^= 1;
    make_envelope(other, sizeof other, "catalog-key-1", mutated, sig, sizeof sig);
    refuse("a flipped payload byte", other, now, pk);

    memcpy(flipped, sig, sizeof flipped);
    flipped[0] ^= 1;
    make_envelope(other, sizeof other, "catalog-key-1", payload, flipped, sizeof flipped);
    refuse("a flipped signature byte", other, now, pk);

    make_envelope(other, sizeof other, "catalog-key-2", payload, sig, sizeof sig);
    refuse("a wrong key_id", other, now, pk);

    make_payload(payload, sizeof payload, "other_catalog", 7, "2030-01-01T00:00:00Z", "0100000000010000",
                 "Super Mario Odyssey", "true", "exact", "\"1.4.1\"", "1.4.1");
    sign_text(secret, payload, sig);
    make_envelope(other, sizeof other, "catalog-key-1", payload, sig, sizeof sig);
    refuse("a wrong document_type", other, now, pk);

    make_payload(payload, sizeof payload, "game_catalog", 0, "2030-01-01T00:00:00Z", "0100000000010000",
                 "Super Mario Odyssey", "true", "exact", "\"1.4.1\"", "1.4.1");
    sign_text(secret, payload, sig);
    make_envelope(other, sizeof other, "catalog-key-1", payload, sig, sizeof sig);
    refuse("revision 0", other, now, pk);

    make_payload(payload, sizeof payload, "game_catalog", 7, "2020-01-01T00:00:00Z", "0100000000010000",
                 "Super Mario Odyssey", "true", "exact", "\"1.4.1\"", "1.4.1");
    sign_text(secret, payload, sig);
    make_envelope(other, sizeof other, "catalog-key-1", payload, sig, sizeof sig);
    refuse("an expired catalog", other, now, pk);

    // Missing envelope fields, and wrong types.
    refuse("an envelope without a signature",
           "{\"key_id\":\"catalog-key-1\",\"payload\":\"e30=\"}", now, pk);
    refuse("an envelope with a numeric key_id", "{\"key_id\":5,\"payload\":\"e30=\",\"signature\":\"AAAA\"}", now, pk);
    refuse("an envelope with a numeric payload", "{\"key_id\":\"catalog-key-1\",\"payload\":5,\"signature\":\"AAAA\"}",
           now, pk);

    // Missing payload fields (each one signed, so only the parser can refuse it).
    const char *bad[] = {
        "{\"revision\":7,\"expires_at\":\"2030-01-01T00:00:00Z\",\"games\":[]}",
        "{\"document_type\":\"game_catalog\",\"expires_at\":\"2030-01-01T00:00:00Z\",\"games\":[]}",
        "{\"document_type\":\"game_catalog\",\"revision\":7,\"games\":[]}",
        "{\"document_type\":\"game_catalog\",\"revision\":7,\"expires_at\":\"2030-01-01T00:00:00Z\"}",
        "{\"document_type\":\"game_catalog\",\"revision\":\"7\",\"expires_at\":\"2030-01-01T00:00:00Z\",\"games\":[]}",
        "{\"document_type\":\"game_catalog\",\"revision\":7,\"expires_at\":\"2030-01-01T00:00:00Z\",\"games\":[{}]}",
        "{\"document_type\":\"game_catalog\",\"revision\":7,\"expires_at\":\"2030-01-01T00:00:00Z\",\"games\":["
        "{\"title_ids\":[\"0100000000010000\"],\"enabled\":true}]}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        sign_text(secret, bad[i], sig);
        make_envelope(other, sizeof other, "catalog-key-1", bad[i], sig, sizeof sig);
        char label[64];
        snprintf(label, sizeof label, "payload missing a field (%zu)", i);
        refuse(label, other, now, pk);
    }

    // Bad base64 and truncation.
    refuse("bad base64 in the payload",
           "{\"key_id\":\"catalog-key-1\",\"payload\":\"!!!!\",\"signature\":\"AAAA\"}", now, pk);
    char p64[8192], s64[512];
    b64_encode((const uint8_t *)"{}", 2, p64);
    b64_encode(sig, 3, s64);
    char short_sig[9000];
    snprintf(short_sig, sizeof short_sig,
             "{\"key_id\":\"catalog-key-1\",\"payload\":\"%s\",\"signature\":\"%s\"}", p64, s64);
    refuse("a short signature", short_sig, now, pk);
    snprintf(other, sizeof other, "%s", envelope);
    other[strlen(other) / 2] = 0;
    refuse("a truncated envelope", other, now, pk);
    const char *truncated_payload = "{\"document_type\":\"game_catalog\"";
    sign_text(secret, truncated_payload, sig);
    make_envelope(other, sizeof other, "catalog-key-1", truncated_payload, sig, sizeof sig);
    refuse("a truncated payload", other, now, pk);

    check(1, "all refusal cases exercised");
}

static void test_curl_config(void) {
    HttpsHeader hdrs[] = {{"Authorization", "Bearer a\"b\\c"}};
    const char *body = "a\"b\\c";
    char why[256] = {0};
    char *cfg = https_curl_config("POST", "https://nextendo.network/oauth?code=secret", hdrs, 1, body, strlen(body),
                                  1024, "/tmp/nextendo-headers", why, sizeof why);
    check(cfg != NULL, "the curl config is built (%s)", why);
    if (cfg) {
        check(strstr(cfg, "url = \"https://nextendo.network/oauth?code=secret\"") != NULL, "the URL is quoted");
        check(strstr(cfg, "request = \"POST\"") != NULL, "the method is quoted");
        check(strstr(cfg, "header = \"Authorization: Bearer a\\\"b\\\\c\"") != NULL,
              "quotes and backslashes are escaped in a header");
        check(strstr(cfg, "data-binary = \"a\\\"b\\\\c\"") != NULL, "quotes and backslashes are escaped in the body");
        check(strstr(cfg, "proto = \"=https\"") != NULL && strstr(cfg, "proto-redir = \"=https\"") != NULL,
              "only https is allowed");
        check(strstr(cfg, "connect-timeout = \"15\"") != NULL && strstr(cfg, "max-time = \"30\"") != NULL,
              "the timeouts are in the config");
        check(strstr(cfg, "write-out = \"%{stderr}%{http_code}\\n\"") != NULL, "the status write-out is in the config");
        check(strstr(cfg, "max-filesize = \"1024\"") != NULL, "the size limit is in the config");
        free(cfg);
    }

    HttpsHeader nl = {"X-Test", "one\ntwo"};
    why[0] = 0;
    cfg = https_curl_config("GET", "https://nextendo.network/", &nl, 1, NULL, 0, 0, "/tmp/h", why, sizeof why);
    check(cfg == NULL && why[0], "a newline in a header value is refused (%s)", why[0] ? why : "no reason");

    HttpsHeader cr = {"X-Test", "one\rtwo"};
    why[0] = 0;
    cfg = https_curl_config("GET", "https://nextendo.network/", &cr, 1, NULL, 0, 0, "/tmp/h", why, sizeof why);
    check(cfg == NULL && why[0], "a carriage return in a header value is refused (%s)", why[0] ? why : "no reason");

    why[0] = 0;
    cfg = https_curl_config("GET", "http://nextendo.network/", NULL, 0, NULL, 0, 0, "/tmp/h", why, sizeof why);
    check(cfg == NULL && why[0], "a non-https URL is refused (%s)", why[0] ? why : "no reason");

    // A newline in the body is escaped into one config line, not written raw.
    const char *body2 = "one\ntwo";
    why[0] = 0;
    cfg = https_curl_config("POST", "https://nextendo.network/", NULL, 0, body2, strlen(body2), 0, "/tmp/h", why,
                            sizeof why);
    check(cfg != NULL && strstr(cfg, "data-binary = \"one\\ntwo\"") != NULL, "a newline in the body is escaped");
    free(cfg);
}

static void test_real_catalog(void) {
    FILE *f = fopen("tests/data/nextendo-game-catalog.json", "rb");
    check(f != NULL, "the real catalog fixture is readable");
    if (!f) return;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        check(0, "the real catalog fixture can be sized");
        return;
    }
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *json = malloc((size_t)n + 1);
    if (!json || fread(json, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(json);
        check(0, "the real catalog fixture can be read");
        return;
    }
    fclose(f);
    json[n] = 0;

    const char *p = strstr(json, "\"payload\":\"");
    const char *s = strstr(json, "\"signature\":\"");
    check(p != NULL && s != NULL, "the real catalog has an envelope");
    if (!p || !s) {
        free(json);
        return;
    }
    p += 11;
    size_t plen = strcspn(p, "\"");
    char saved = p[plen];
    ((char *)p)[plen] = 0;  // (b64_decode takes a C string; the envelope continues after the value's quote)
    char *payload = malloc(plen / 4 * 3 + 4);
    size_t payload_len = 0;
    bool decoded = payload && b64_decode(p, (uint8_t *)payload, plen / 4 * 3 + 4, &payload_len);
    ((char *)p)[plen] = saved;
    check(decoded, "the real payload decodes (%zu bytes)", payload_len);
    if (!decoded) {
        free(payload);
        free(json);
        return;
    }
    payload[payload_len] = 0;

    const char *e = strstr(payload, "\"expires_at\":\"");
    int y = 0, mo = 0, d = 0, hh = 0, mm = 0, ss = 0;
    if (e && sscanf(e + 14, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &hh, &mm, &ss) == 6) {
        int64_t expires = iso_to_unix(y, mo, d, hh, mm, ss);
        Catalog c;
        char why[256] = {0};
        bool ok = catalog_parse_verify(json, strlen(json), expires - 60, nextendo_catalog_pubkey(), &c, why,
                                       sizeof why);
        check(ok, "the real catalog verifies at its issue time (%s)", why);
        check(ok && c.expires_at == expires, "the real expires_at parsed (%lld)", (long long)c.expires_at);
        check(ok && c.revision >= 1, "the real revision is at least 1 (%lld)", (long long)c.revision);
        check(ok && !strcmp(c.document_type, "game_catalog"), "the real document_type is game_catalog");
        const CatalogGame *g = ok ? catalog_find_game(&c, "0100000000010000") : NULL;
        check(g != NULL && g->enabled && !strcmp(g->policy, "exact"), "Super Mario Odyssey is listed and enabled");
        check(ok && catalog_check_game(&c, "0100000000010000", "1.4.1") == CATALOG_ACCEPTED,
              "the real catalog accepts Super Mario Odyssey 1.4.1");
        check(ok && catalog_check_game(&c, "0100000000010000", "1.3.0") == CATALOG_WRONG_VERSION,
              "the real catalog refuses Super Mario Odyssey 1.3.0");
        long long real_revision = (long long)c.revision;
        int iso_len = (int)strcspn(e + 14, "\"");
        check(!catalog_parse_verify(json, strlen(json), expires, nextendo_catalog_pubkey(), &c, why, sizeof why),
              "the real catalog is refused at exactly its expiry");
        printf("     (real catalog: revision %lld, expires %.*s, expires_at %lld)\n", real_revision, iso_len,
               e + 14, (long long)expires);
    } else {
        check(0, "the real payload has an expires_at");
    }
    free(payload);
    free(json);
}

int main(void) {
    uint8_t seed[32], secret[64], pk[32];
    for (int i = 0; i < 32; i++) seed[i] = (uint8_t)(i * 7 + 3);
    crypto_ed25519_key_pair(secret, pk, seed);

    // The real key is baked in and must have decoded.
    check(nextendo_catalog_pubkey() != NULL, "the baked-in Nextendo public key decodes");

    test_good_and_versions(secret, pk);
    test_refusals(secret, pk);
    test_curl_config();
    test_real_catalog();

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
