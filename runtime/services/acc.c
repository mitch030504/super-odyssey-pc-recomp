// acc:u0 (one local user) and the preselected-user launch parameter.
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <mbedtls/pk.h>

#include "../hle.h"
#include "../ipc.h"
#include "../net/idtoken.h"
#include "../paths.h"
#include "../platform.h"
#include "../settings.h"
#include "acc.h"

// The one local user. Offline (vanilla) a fixed id; online (settings_online: a code mod's multiplayer, whose servers
// tell players apart by this id) one of this install's own - random, made once and kept in the data root - so two
// players of this port on one server aren't the same player. Its nickname: settings_player_name - ODYSSEY_PLAYER_NAME,
// else the menu's Player name, else "Link".
uint8_t g_user_id[16] = {0x4c, 0x41, 0x52, 0x65, 0x63, 0x6f, 0x6d, 0x70, 0x01, 0, 0, 0, 0, 0, 0, 0x01};

void acc_user_id_init(void) {
    static int done;
    if (done || !settings_online()) return;
    done = 1;
    char path[1200];
    snprintf(path, sizeof path, "%s/online-account.bin", rt_data_root());
    uint8_t id[16];
    FILE *f = fopen(path, "rb");
    if (f && fread(id, 1, 16, f) == 16) {
        fclose(f);
        memcpy(g_user_id, id, 16);
        return;
    }
    if (f) fclose(f);
    for (int i = 0; i < 16; i += 4) {
#ifdef _WIN32
        unsigned int r = 0;
        rand_s(&r);
#else
        uint32_t r = arc4random();
#endif
        memcpy(id + i, &r, 4);
    }
    id[15] |= 1;  // (never the zero id: nn::account's "no user")
    if ((f = fopen(path, "wb"))) { fwrite(id, 1, 16, f); fclose(f); }
    memcpy(g_user_id, id, 16);
    LOG("[acc] online: this install's own account id (%s)\n", path);
}

static const char *user_name(void) {
    return settings_player_name();
}

static void write_uid_list(IpcReq *req) {
    IpcBuf *c = out_buf(req, 0);
    if (!c) return;
    memset((void *)(uintptr_t)c->addr, 0, c->size);
    if (c->size >= 16) memcpy((void *)(uintptr_t)c->addr, g_user_id, 16);
}

static void profile(Service *s, IpcReq *req, IpcResp *resp) {
    (void)s;
    switch (req->cmd) {
    case 0: case 1: {  // Get / GetBase -> ProfileBase {uid, u64 timestamp, nickname[0x21]}
        memset(resp->data, 0, 0x38);
        memcpy(resp->data, g_user_id, 16);
        *(uint64_t *)(resp->data + 16) = 1600000000;
        snprintf((char *)resp->data + 24, 0x21, "%s", user_name());  // (nickname: 0x20 bytes and its terminator)
        resp_size(resp, 0x38);
        if (req->cmd == 0 && out_buf(req, 0)) memset((void *)(uintptr_t)out_buf(req, 0)->addr, 0, out_buf(req, 0)->size);
        break;
    }
    case 10: OUT(uint32_t, 0) = 0; resp_size(resp, 4); break;  // GetImageSize
    case 11: OUT(uint32_t, 0) = 0; resp_size(resp, 4); break;  // LoadImage
    default: LOG("[acc] IProfile cmd %u (ok)\n", req->cmd);
    }
}

// ------------------------------------------------------------------ Nextendo id_token (docs/NEXTENDO.md, B4)
// A game token provider is registered by runtime/net/nextendo.c (another worker); nothing here registers one. While
// the Nextendo setting is on and the provider has a token, the manager answers with the Nextendo account's pid and a
// self-built BAAS id_token. Otherwise every command takes the vanilla path below, byte for byte and log for log.
#define ACC_NX2_MAX 8192
#define ACC_TTL 10800        // the id_token's 3 hours
#define ACC_REBUILD 9000     // rebuild once less than 30 minutes (1800 s) remain
#define ACC_TV_MAX 64

static AccTokenProvider g_provider;
static bool g_unknown_version_logged;

typedef struct {
    bool valid;
    char *token;   // the JWT bytes (not NUL-terminated usage: len is the size)
    size_t len;
    char nx2[ACC_NX2_MAX];
    uint64_t pid;
    char tv[ACC_TV_MAX];
    time_t iat, exp;
} AccIdToken;

static AccIdToken g_token;

static void acc_token_clear(void) {
    if (g_token.token) {
        memset(g_token.token, 0, g_token.len);  // (keep the token out of freed heap too)
        free(g_token.token);
    }
    memset(&g_token, 0, sizeof g_token);
}

RT_ON_RESET(acc_nextendo_reset) { acc_token_clear(); }

void acc_set_token_provider(AccTokenProvider fn) {
    g_provider = fn;
    acc_token_clear();  // a different provider's token is not this one's
}

const char *acc_game_display_version(void) {
    const char *env = getenv("ODYSSEY_GAME_DISPLAY_VERSION");
    if (env && *env) return env;

    static char version[17];
    const char *root = rt_data_root();
    if (!root || !*root) return NULL;
    char path[1200];
    if ((size_t)snprintf(path, sizeof path, "%s/extracted/control.nacp", root) >= sizeof path) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    bool ok = fseek(f, 0x3060, SEEK_SET) == 0 && fread(version, 1, 16, f) == 16;
    fclose(f);
    if (!ok) return NULL;

    // The display version is a fixed 0x10-byte string: it ends at the first NUL or the field's end.
    size_t n = 0;
    while (n < 16 && version[n]) n++;
    version[n] = 0;
    while (n && (version[n - 1] == ' ' || version[n - 1] == '\t')) version[--n] = 0;
    if (!n) return NULL;
    for (size_t i = 0; i < n; i++)
        if ((unsigned char)version[i] < 0x20 || (unsigned char)version[i] > 0x7e) return NULL;
    return version;
}

static mbedtls_pk_context g_key;
static bool g_key_initialised;
static uint8_t g_sub[16], g_di[16];
static int g_material;  // 0 not tried, 1 ready, -1 failed

static bool acc_install_material(char *why, size_t wcap) {
    if (g_material == 1) return true;
    if (g_material == -1) {
        snprintf(why, wcap, "this install's key or ids could not be loaded");
        return false;
    }
    if (!g_key_initialised) {
        mbedtls_pk_init(&g_key);
        g_key_initialised = true;
    }
    const char *root = rt_data_root();
    if (!root || !*root) {
        snprintf(why, wcap, "no data root");
        g_material = -1;
        return false;
    }
    char dir[1200], key_path[1300], ids_path[1300];
    if ((size_t)snprintf(dir, sizeof dir, "%s/nextendo", root) >= sizeof dir ||
        (size_t)snprintf(key_path, sizeof key_path, "%s/idtoken-key.pem", dir) >= sizeof key_path ||
        (size_t)snprintf(ids_path, sizeof ids_path, "%s/idtoken-ids.bin", dir) >= sizeof ids_path) {
        snprintf(why, wcap, "the data folder path is too long");
        g_material = -1;
        return false;
    }
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        snprintf(why, wcap, "can't create %s", dir);
        g_material = -1;
        return false;
    }
    if (!idtoken_key_load_or_create(key_path, &g_key, why, wcap)) {
        g_material = -1;
        return false;
    }
    if (!idtoken_ids_load_or_create(ids_path, g_sub, g_di, why, wcap)) {
        mbedtls_pk_free(&g_key);
        mbedtls_pk_init(&g_key);
        g_material = -1;
        return false;
    }
    g_material = 1;
    return true;
}

// The token for this nx2/pid/tv, from the cache while it is the same account, game version and token and still has
// more than 30 minutes of its 3 hours. Builds and caches a fresh one otherwise. Never logs the token or the nx2.
static bool acc_ensure_token(const char *nx2, uint64_t pid, char *why, size_t wcap) {
    const char *tv = acc_game_display_version();
    if (!tv || !*tv) {
        if (!g_unknown_version_logged) {
            g_unknown_version_logged = true;
            LOG("[acc] Nextendo: the game's display version is unknown (control.nacp missing); no id_token\n");
        }
        snprintf(why, wcap, "the game's display version is unknown");
        return false;
    }

    time_t now = time(NULL);
    if (g_token.valid && g_token.token && g_token.len && g_token.pid == pid && !strcmp(g_token.nx2, nx2) &&
        !strcmp(g_token.tv, tv) && now < g_token.iat + ACC_REBUILD)
        return true;

    if (!acc_install_material(why, wcap)) return false;

    IdTokenInput in;
    memset(&in, 0, sizeof in);
    in.nx2 = nx2;
    in.tv = tv;
    memcpy(in.sub, g_sub, 16);
    memcpy(in.di, g_di, 16);

    char *token = NULL;
    size_t len = 0, cap = 4096;
    for (;;) {
        token = malloc(cap);
        if (!token) {
            snprintf(why, wcap, "out of memory");
            return false;
        }
        if (idtoken_build(&in, &g_key, token, cap, &len, why, wcap)) break;
        free(token);
        token = NULL;
        if (len >= cap) {  // (the builder's answer when the buffer was too small: len is what it needs)
            cap = len + 1;
            continue;
        }
        return false;
    }

    if (strlen(nx2) >= sizeof g_token.nx2 || strlen(tv) >= sizeof g_token.tv) {
        free(token);
        snprintf(why, wcap, "the token or version is too long for the cache");
        return false;
    }

    acc_token_clear();
    g_token.token = token;
    g_token.len = len;
    g_token.valid = true;
    g_token.pid = pid;
    snprintf(g_token.nx2, sizeof g_token.nx2, "%s", nx2);
    snprintf(g_token.tv, sizeof g_token.tv, "%s", tv);
    g_token.iat = now;
    g_token.exp = now + ACC_TTL;
    LOG("[acc] Nextendo id_token for pid %llu, tv %s, expires in %lld min\n", (unsigned long long)pid, tv,
        (long long)((g_token.exp - now) / 60));
    return true;
}

typedef struct {
    uint32_t result;
    KEvent *event;
    uint32_t event_w, event_r;
} AccAsync;

static void acc_async_close(Service *s) {
    free(s->state);
    s->state = NULL;
}

static void async_context(Service *s, IpcReq *req, IpcResp *resp) {
    AccAsync *a = s->state;
    switch (req->cmd) {
    case 0:  // GetSystemEvent: a readable handle of an event that is already signalled (the work is done)
        if (!a->event) {
            a->event = kernel_create_event_pair(&a->event_w, &a->event_r);
            if (a->event) {
                pthread_mutex_lock(&g_klock);
                kernel_signal(a->event);
                pthread_mutex_unlock(&g_klock);
            }
        }
        if (a->event) resp->copy_handles[resp->ncopy++] = a->event_r;
        break;
    case 1: break;  // Cancel: already done
    case 2: OUT(uint8_t, 0) = 1; resp_size(resp, 1); break;  // HasDone
    case 3: resp->result = a->result; break;                 // GetResult: the answer
    default: LOG("[acc] IAsyncContext cmd %u (ok)\n", req->cmd); resp_size(resp, 0x10);
    }
}

static void manager(Service *s, IpcReq *req, IpcResp *resp) {
    (void)s;
    if (settings_nextendo() && g_provider) {
        char nx2[ACC_NX2_MAX];
        uint64_t pid = 0;
        bool have = false;
        if (req->cmd) {
            memset(nx2, 0, sizeof nx2);
            have = g_provider(nx2, sizeof nx2, &pid) && nx2[0] != 0;
            nx2[sizeof nx2 - 1] = 0;  // (never trust a provider that filled the buffer without its terminator)
        }
        switch (req->cmd) {
        case 0:  // CheckAvailability: success, which is also today's answer
            break;
        case 1:  // GetAccountId: the Nextendo account's pid, else today's fixed id
            if (have) {
                OUT(uint64_t, 0) = pid;
                resp_size(resp, 8);
            } else {
                OUT(uint64_t, 0) = 0x1234567890abcdefull;
                resp_size(resp, 8);
            }
            break;
        case 2: {  // EnsureIdTokenCacheAsync -> IAsyncContext; the token is made now
            if (!have) {
                LOG("[acc] IManagerForApplication cmd %u (ok)\n", req->cmd);
                resp_size(resp, 0x10);
                break;
            }
            AccAsync *a = calloc(1, sizeof *a);
            if (!a) {
                resp->result = ACC_NO_ID_TOKEN;
                break;
            }
            char why[256] = {0};
            if (!acc_ensure_token(nx2, pid, why, sizeof why)) {
                a->result = ACC_NO_ID_TOKEN;
                LOG("[acc] Nextendo: no id_token (%s)\n", why[0] ? why : "unknown reason");
            }
            Service *ctx = service_new("IAsyncContext", async_context, a);
            if (!ctx) {
                free(a);
                resp->result = ACC_NO_ID_TOKEN;
                break;
            }
            ctx->on_close = acc_async_close;
            ipc_return_object(resp, ctx);
            break;
        }
        case 3: {  // LoadIdTokenCache -> the token's bytes, u32 size; too small a buffer fails, never truncates
            if (!have) {
                LOG("[acc] IManagerForApplication cmd %u (ok)\n", req->cmd);
                resp_size(resp, 0x10);
                break;
            }
            char why[256] = {0};
            if (!acc_ensure_token(nx2, pid, why, sizeof why)) {
                LOG("[acc] Nextendo: no id_token (%s)\n", why[0] ? why : "unknown reason");
                resp->result = ACC_NO_ID_TOKEN;
                break;
            }
            IpcBuf *b = out_buf(req, 0);
            if (!b || g_token.len > b->size) {
                LOG("[acc] Nextendo: the id_token (%zu bytes) does not fit the game's buffer (%llu)\n", g_token.len,
                    b ? (unsigned long long)b->size : 0ull);
                resp->result = ACC_NO_ID_TOKEN;
                break;
            }
            memcpy((void *)(uintptr_t)b->addr, g_token.token, g_token.len);
            OUT(uint32_t, 0) = (uint32_t)g_token.len;
            resp_size(resp, 4);
            break;
        }
        default:
            LOG("[acc] IManagerForApplication cmd %u (ok)\n", req->cmd);
            resp_size(resp, 0x10);
        }
        return;
    }

    // The vanilla answer, unchanged.
    switch (req->cmd) {
    case 0: break;  // CheckAvailability
    case 1: OUT(uint64_t, 0) = 0x1234567890abcdefull; resp_size(resp, 8); break;  // GetAccountId
    default: LOG("[acc] IManagerForApplication cmd %u (ok)\n", req->cmd); resp_size(resp, 0x10);
    }
}

SERVICE("acc:u0", acc_u0) {
    (void)s;
    acc_user_id_init();
    switch (req->cmd) {
    case 0: OUT(int32_t, 0) = 1; resp_size(resp, 4); break;  // GetUserCount
    case 1: OUT(uint8_t, 0) = !memcmp(req->data, g_user_id, 16); resp_size(resp, 1); break;
    case 2: case 3: case 141: write_uid_list(req); break;  // ListAllUsers / ListOpenUsers / ListQualifiedUsers
    case 4: case 51: memcpy(resp->data, g_user_id, 16); resp_size(resp, 16); break;  // GetLastOpenedUser
    case 5: ipc_return_object(resp, service_new("IProfile", profile, NULL)); break;
    case 50: OUT(uint8_t, 0) = 0; resp_size(resp, 1); break;
    case 100: case 140: break;  // InitializeApplicationInfo
    case 101: ipc_return_object(resp, service_new("IManagerForApplication", manager, NULL)); break;
    case 150: OUT(uint8_t, 0) = 0; resp_size(resp, 1); break;  // IsUserAccountSwitchLocked
    default: LOG("[acc] acc:u0 cmd %u (ok)\n", req->cmd); resp_size(resp, 0x10);
    }
}

void acc_test_u0(Service *s, IpcReq *req, IpcResp *resp) { acc_u0(s, req, resp); }
void acc_test_manager(Service *s, IpcReq *req, IpcResp *resp) { manager(s, req, resp); }
