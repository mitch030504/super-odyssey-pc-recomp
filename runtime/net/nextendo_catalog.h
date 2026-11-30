// Nextendo's signed game catalog (docs/NEXTENDO.md, B3): the envelope and payload are Ed25519-signed, and the client
// refuses to go online for a game version the catalog does not accept. The signature is checked before anything in
// the payload is believed; the cache is the raw envelope, so every use checks the signature again.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CATALOG_MAX_GAMES      128
#define CATALOG_MAX_TITLE_IDS  8
#define CATALOG_MAX_VERSIONS   16
#define CATALOG_TITLE_ID_LEN   16
#define CATALOG_VERSION_LEN    32
#define CATALOG_NAME_LEN       128
#define CATALOG_POLICY_LEN     24

typedef struct {
    char title_ids[CATALOG_MAX_TITLE_IDS][CATALOG_TITLE_ID_LEN + 1];
    int ntitle_ids;
    char name[CATALOG_NAME_LEN];
    bool enabled;
    char policy[CATALOG_POLICY_LEN];
    char accepted[CATALOG_MAX_VERSIONS][CATALOG_VERSION_LEN];
    int naccepted;
    char recommended[CATALOG_VERSION_LEN];
} CatalogGame;

typedef struct {
    char document_type[32];
    int64_t revision;
    int64_t expires_at;  // Unix seconds
    CatalogGame games[CATALOG_MAX_GAMES];
    int ngames;
} Catalog;

typedef enum {
    CATALOG_ACCEPTED = 0,   // this title and version are listed, enabled and accepted
    CATALOG_WRONG_VERSION,  // the title is enabled, but this version is not accepted
    CATALOG_NOT_LISTED,     // no entry has this title id (or the catalog could not be loaded)
    CATALOG_DISABLED,       // the title is listed but disabled
} CatalogVerdict;

// Verifies and parses one envelope: key_id == "catalog-key-1", the base64 payload and signature, Ed25519 over the
// payload bytes, then document_type == "game_catalog", revision >= 1 and expires_at > now_unix. Every failure sets a
// short reason in why. out is cleared first; a false return leaves it empty.
bool catalog_parse_verify(const char *json, size_t len, int64_t now_unix, const uint8_t pubkey[32], Catalog *out,
                          char *why, size_t cap);

// The entry for a 16-hex-digit title id (case-insensitive), or NULL. The pointer lives in c.
const CatalogGame *catalog_find_game(const Catalog *c, const char *title_id_hex16);

// The verdict for one title and display version. Versions are dotted numbers; missing trailing parts are 0, so
// 4.0.1 == 4.0.1.0. Only the exact policy is understood: another policy makes every version a wrong version.
CatalogVerdict catalog_check_game(const Catalog *c, const char *title_id_hex16, const char *display_version);

// The game's accepted versions, comma-separated, for a refusal message. "" when the game is not listed.
void catalog_accepted_text(const CatalogGame *g, char *out, size_t cap);

// Nextendo's catalog public key, decoded once from the base64 in the integration guide. NULL if the baked-in text is
// somehow not a 32-byte key (a programming error; the tests catch it).
const uint8_t *nextendo_catalog_pubkey(void);

// Fetches (or reuses the cache of) https://nextendo.network/service-catalog/v1/game-catalog, verifies it and keeps
// the raw envelope in <data root>/nextendo/game-catalog.json. The cache is used only while it is not expired.
bool nextendo_catalog_refresh(char *why, size_t cap);

// The running game's verdict, loading/refreshing the catalog as needed. If the catalog cannot be loaded, this answers
// CATALOG_NOT_LISTED (fail closed: no catalog, no online) and puts the reason in why. accepted receives the listed
// accepted versions for a message. Thread-safe.
CatalogVerdict nextendo_catalog_verdict(const char *title_id_hex16, const char *display_version, char *accepted,
                                        size_t accepted_cap, char *why, size_t cap);

#ifdef __cplusplus
}
#endif
