// The BAAS id_token Nextendo hands the game (docs/NEXTENDO.md, B4): a JWT in the shape Nintendo's account server would
// issue, with the Nextendo game token (nx2) in its nnex claim. Pure construction and the two per-install files (the
// signing key and the random account ids); runtime/services/acc.c owns the cache.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <mbedtls/pk.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct IdTokenInput {
    const char *nx2;      // the Nextendo game token, opaque (it is JSON-escaped, never assumed clean)
    const char *tv;       // the game's installed display version, e.g. "1.4.1"; never guessed
    uint8_t sub[16];      // this install's random account id (32 lowercase hex digits in the token)
    uint8_t di[16];       // this install's random device id (di and bs:did)
    uint64_t iat;         // seconds since the epoch; 0 = now (tests use a fixed value)
} IdTokenInput;

// Build a signed RS256 id_token into out (a NUL-terminated string) with room for cap bytes. len gets its byte count
// (without the terminator). If out is NULL/cap is 0, or cap is too small, this returns false and *len gets the size
// needed (again without the terminator), so a caller can allocate and retry. why is a short reason, never the token.
bool idtoken_build(const IdTokenInput *in, const mbedtls_pk_context *key, char *out, size_t cap, size_t *len,
                   char *why, size_t wcap);

// Load the per-install RSA 2048 signing key at path, or generate one (e = 65537) and store it there as PEM, created
// with mode 0600 where the OS has modes. key must be initialised and empty; it is left empty on failure. A corrupt or
// foreign file is a clear error, not a crash and not a replacement.
bool idtoken_key_load_or_create(const char *path, mbedtls_pk_context *key, char *why, size_t wcap);

// Load this install's 32 random bytes (sub then di) at path, or make and store them (mode 0600 on POSIX).
bool idtoken_ids_load_or_create(const char *path, uint8_t sub[16], uint8_t di[16], char *why, size_t wcap);

#ifdef __cplusplus
}
#endif
