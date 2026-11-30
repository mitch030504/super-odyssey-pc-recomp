# Nextendo Network client + SMOO-Plus SR-1.0.0 (plan, approved 2026-11-30, not started)

Status: **nothing of this plan is implemented yet**. It was researched and approved by the owner on 2026-11-30, and the
session ended (low quota) before any code. Start at "Order and workers" below. Sources:
- Nextendo integration guide: https://wiki.nextendo.network/integration (its text is in the wiki's
  `assets/js/pages/integration-guide.js`; the developer reference is `developers-docs.js`).
- Signed game catalog: https://nextendo.network/service-catalog/v1/game-catalog (SMO entry: exact 1.4.1).
- Repos: https://git.nextendo.network/NextendoNetwork (Forgejo; GitHub mirror github.com/NextendoNetwork): nextendo-account
  (oauth.go, main.go: /api/nex-token, online gates), baas-jwks, Ryujinx-Nextendo README (attestation, DNS-MITM).
  All PolyForm Shield 1.0.0: read for reference, never copy code.
- Precedent: github.com/Vnnc1/MK8-online, docs/en/log/nextendo.md (a static recomp's Nextendo client; stopped at TLS trust).
- SMOO-Plus: github.com/SMOO-Plus/SMOO-Plus (release SR-1.0.0, branch speedrun-clean); servers
  github.com/KleinTimmi/Smoo-Plus-Server (master = speedrun packet set) and github.com/Sanae6/SmoOnlineServer.

## Context

The owner asked:
- to update SMOO-Plus to its latest commit and make the recomp compatible with **Nextendo Network**;
- "ideally make the entire thing Nextendo compatible";
- to check how games get admitted to Nextendo.

Feasibility findings (2026-11-30, read-only research):

**SMOO-Plus "latest commit"**
- The default branch `hakkun` is at 4ca07c86 (2026-05-07), 70 commits past 0.6.0-pre.
- It has no official build, and its CI artifacts have expired.
- `HackCapInf` changed layout (`capRotQuat` moved), so it can't play with official 0.6.0-pre players.
- No server release matches it: server master numbers packets differently (CheckpointGet = 14, the mod's = 19).
- The newest official release is **SR-1.0.0** (2026-07-28, branch `speedrun-clean`, Switch + Emulator zips). It is speedrun-only: up to 16 players; shared moons, checkpoints and regional coins; scenario sync; event log; 2D and costume sync. It has no gamemodes, twists or capture sync.

**Nextendo Network**
- A community reimplementation of Switch online: an account server, per-game NEX servers (PRUDP over WebSocket over TLS 443, routed by SNI), dauth, NAT check and BCAT.
- How a **game** gets admitted: Nextendo's team writes its server and lists it in a **signed game catalog** (`/service-catalog/v1/game-catalog`, Ed25519, 61 titles). The catalog pins one exact version per game, and the server checks the `tv` claim.
  - Super Mario Odyssey is listed as `enabled`, `versions.exact`, accepted **1.4.1**, for "Luigi's Balloon World: hide and find balloons online".
  - That is exactly the version this recomp is tuned for. (The 1.0.0 code has the NEX library and `TimeBalloon*` too, but the server only speaks 1.4.1.)
- How a **client** gets admitted: through the self-service **Nextendo Developers** portal.
  - The developer needs a Nextendo account with a verified e-mail and a linked Discord.
  - They register a **public** application (PKCE, loopback redirect `http://127.0.0.1/callback`, any port).
  - It requests the scope **`game.matchmaking`**, the only scope that yields a game token. Third-party nx2 game tokens last 24 hours.
  - Official builds also sign their requests with a baked-in key ("attestation"). Third-party clients are supported but distinguishable.
- The client duties come from the wiki's *Integration guide* (wiki.nextendo.network/integration):
  1. OAuth 2.0 PKCE sign-in on `https://nextendo.network`, then `GET /api/nex-token` (Bearer + `X-Nextendo-Client-Id`).
  2. The `acc` service returns the game a self-built **RS256 BAAS id_token** with the nx2 token in its `nnex` claim, `tv` = the game's display version, and the NSA = the `pid`.
  3. **DNS redirection** of `*.nintendo.net`, `*.nintendo.com`, `*.nintendowifi.net` and `*.nintendo.co.jp`:
     - to `nex.nextendo.network`, or `nat.nextendo.network` for `nncs2-*`;
     - resolved at run time;
     - with the `accounts.nintendo.com` → BAAS app host rewrite.
  4. The game's **TLS inside the emulated `ssl` service**:
     - chain-verified against Nextendo's published roots, pinned by SHA-256 fingerprint (`CN=Nextendo Network CA` A6:54:…:6D:49 and the NPLN root D7:6B:…:0A:01);
     - SNI = the game's hostname (or the last name resolved to that IP);
     - ALPN `http/1.1`.
  5. Then `POST /api/nex-session` heartbeats, and `GET /api/online-status` for refusal reasons: unknown, unverified, discord_unlinked, elsewhere.
  - Nextendo's code is PolyForm Shield, so it is reference only and we write our own. Upstream Ryujinx (MIT) is a fair reference for the `ssl`/`acc` IPC shapes.
- Precedent: the MK8 Deluxe static recomp (Vnnc1/MK8-online) got OAuth and a NEX token working but stopped at TLS trust. That was before the roots were published in the guide.

### Decisions (owner, 2026-11-30)
- **SMOO-Plus: switch to SR-1.0.0**, the official release with official Switch/Emulator builds.
  - My call: 0.6.0-pre stays recognised too. It's already done and tested, and dropping it gains nothing.
- **Nextendo: build the full client side.** The owner registers the Nextendo account and app (verified e-mail, linked Discord, public app with `game.matchmaking`) and hands over the client ID, a public value. Live tests come after that.
  - Claude never creates accounts or registers anything.
- Working rules as before: deepseek workers (`mistral/deepseek-v4-1-flash-1017`, max effort) draft; Claude reviews every hunk, builds, tests and commits locally. Nothing is pushed. The owner's install and saves are never touched. Platform defaults stay switchable by env var. G5: everything is **off by default**.

## Part A: SMOO-Plus SR-1.0.0 (game 1.0.0, the existing code-mod machinery)

1. Fetch the release zips and the release commit's source (tag `SR-1.0.0`, `speedrun-clean`) into `.refs/` (git-ignored). Diff its LibHakkun pin against d1822702, and re-check the OS edges in `runtime/rtld.c` and `runtime/kernel.c` (RoModule layout, svc 0x74/0x75, GetInfo 65001).
2. Generate its manifest with `tools/mod_sites.py` at the release commit, into `data/mods/smoo-plus/SR-1.0.0.json`. Check the `unresolved` list and the run-time switched sites, then add tests in `tools/test_mod_sites.py`.
3. Add a `CodeMod` table entry in `runtime/codemod.c` (name, sha256 of its `subsdk4`, manifest path, game 1.0.0). Detection already handles both zip layouts (`runtime/mods.c`).
4. Build with `make codemod CODEMOD=<SR subsdk4> SITES=data/mods/smoo-plus/SR-1.0.0.json`. Two mods can't both be on (the table logic already handles that).
5. Server pairing:
   - The release notes link Sanae6/SmoOnlineServer, but KleinTimmi/Smoo-Plus-Server master has the speedrun packet set (20-byte header, Checkpoint, CoinCollect, MoonRockHit, GameStart).
   - Find which one the SR client speaks by matching its packet enum, and build that server in the scratchpad.
6. Bring-up on the test copy (`~/sopr-test-100`, `-100b`): boot, the ImGui menu, then two recomp clients. Checkpoint and regional-coin sync, and the event log.

## Part B: Nextendo client (game 1.4.1, the recomp's main version)

A **1.4.1 test copy** is needed first. Extract it read-only from the NSP plus update in `~/Emulation/Switch/Super Mario Odyssey/`, the way the 1.0.0 copy was made; confirm the update file is there. The owner's `~/.local/share/power-moon-recomp` is never used.

**B0. Spike: trace SMO's online flow before building it all (de-risk).** Use a minimal redirect plus a logging TLS stub. Enter Balloon World online and log every service command and hostname. This answers:
- which `acc`, `friends` and `nifm` commands it needs;
- whether it fetches a `jku` / JWKS, which means it **verifies the id_token locally**. That's the one known blocker for a third-party client: if so, the owner asks Nextendo on Discord how third-party clients should sign;
- which TLS hosts and ALPN it uses.

The plan below is adjusted to the trace.

**B1. DNS redirection: `runtime/services/sfdnsres.c`.**
- Rule table: wildcard suffixes to the target names, plus the `accounts.nintendo.com` / `api.accounts.nintendo.com` → `e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com` rewrite.
- Targets are resolved on the host at run time and cached. Server names are switchable: `ODYSSEY_NEXTENDO_HOST` / settings, defaulting to `nex.nextendo.network` / `nat.nextendo.network`.
- A per-IP "last hostname" map, for SNI.
- Active only while Nextendo is on. Unit tests next to `tests/bsd_test.c`.

**B2. `ssl` service: new `runtime/services/ssl.c`, on vendored mbedTLS (`third_party/mbedtls`, Apache-2.0).** Same TLS on Windows, Linux and macOS: own trust store, SNI and ALPN, on the host socket.
- `ISslService` (CreateContext, SetInterfaceVersion, …)
- `ISslContext` (Set/GetOption, CreateConnection, ImportServerPki: the game's Nintendo CAs are accepted but not trusted, …)
- `ISslConnection` (SetSocketDescriptor via a new accessor in `runtime/services/bsd.c` for guest fd → host socket, SetHostName, SetVerifyOption, SetIoMode, DoHandshake, Read, Write, Pending, Peek, Poll, GetVerifyCertError, SetNextAlpnProto, …), with error codes mapped.
- Trust: the Nextendo roots ship in `data/nextendo/` and are checked against the guide's fingerprints at load. Chain and hostname are always verified. No "accept any" mode.
- Tests against a local TLS server with a test CA: SNI, ALPN, wrong root refused, non-blocking I/O.

**B3. Nextendo account: new `runtime/net/nextendo.c` (+ `.h`).**
- **Sign-in:** OAuth PKCE (S256), the system browser (`SDL_OpenURL`), and a `127.0.0.1` listener on a free port (state checked). Then the token exchange, refresh (rotated) and revoke on sign-out.
- **Game token:** `/api/nex-token`, renewed under 24 h; the `/api/nex-session` heartbeat; `/api/online-status` reasons.
- **Signed catalog:** fetched daily and checked with Ed25519 (vendored verifier, e.g. Monocypher's optional ed25519, CC0/BSD), with the public key from the guide. The installed version must be accepted, which for SMO is 1.4.1.
- **HTTPS to `nextendo.network`:** publicly trusted, always verified with the OS trust store. Extend the updater's per-platform clients (`runtime/updater.c`: WinHTTP, the macOS client, and Linux curl with its config on stdin so no token appears in `ps`) into a small `net_https` with POST and headers.
- **Refresh-token storage:**
  - Windows: DPAPI.
  - macOS: Keychain.
  - Linux: Secret Service via `libsecret`, opened at run time; otherwise a 0600 file in the data root, with the menu saying so.
  - Never in logs.
- **Client ID:** `ODYSSEY_NEXTENDO_CLIENT_ID` / a setting, from the owner's registration. Sent as `X-Nextendo-Client-Id` on every call.

**B4. `acc` service: `runtime/services/acc.c`.** When signed in, online, and the catalog accepts the version:
- NSA id = `pid`.
- `EnsureIdTokenCacheAsync` / `LoadIdTokenCache` (`GetIdTokenData`) return an RS256 JWT:
  - header `alg RS256`, `typ id_token`;
  - claims `iss`, `aud`, `sub`, `jti`, `di`, `bs:did`, `sn`, `hm`, `app_id`, `tv`, `nnex`;
  - `exp` = `iat` + 3 h;
  - signed with a per-install RSA key (mbedTLS), unless B0 shows local verification;
  - rebuilt when the token, version or account changes.
- Network-service availability and license queries answer "available".
- `tv` comes from the game's `control.nacp` display version.
- Offline and vanilla behaviour stays exactly as today.

**B5. `nifm` / `friends`:** online only when the `online` setting is on and Nextendo is signed in (`runtime/hle/nifm.c`). Minimal `friend:u` only if B0 shows SMO calls it: presence via the heartbeat, no fake friend lists.

**B6. Menu (`runtime/ui/menu.mm`, Mods tab → Online section):** "Nextendo account": Sign in / Sign out, the signed-in name, and the refusal reason from `online-status`, alongside the existing Online toggle. All off by default.

**Order and workers**
1. A1–A2 (SMOO SR-1.0.0 research and manifest) runs in parallel with B0 (spike) and B2 (ssl and mbedTLS).
2. Then B1 and B3, then B4–B6, then A3–A6.
3. Each worker gets a fixed file list, the test data root and no git. I integrate.

## Verification

- **Unit tests** (new make targets):
  - `test-ssl`: local TLS server; SNI, ALPN, root pinning, refusal of other roots, non-blocking.
  - `test-dns-redirect`: rules, rewrite, SNI map.
  - `test-nextendo`: PKCE against a local mock OAuth server; state, refresh rotation, 401/403/429; the catalog's Ed25519 check (good, bad, expired); no tokens in logs.
  - `test-acc-idtoken`: JWT structure and RS256 signature verified with mbedTLS.
  - The existing `test-bsd`, `test-codemod*` and `check_vanilla.sh` (0 diff) still pass.
- **Vanilla unchanged:** Nextendo off by default. With it off, no DNS rule, no `ssl` session to Nextendo, and `acc` unchanged. Windows and macOS still build (mbedTLS vendored, platform HTTPS paths).
- **SR-1.0.0:** two recomp clients on the paired server; checkpoint and coin sync; the ImGui menu; no FATAL.
- **Live Nextendo** (after the owner registers the app):
  - sign-in in the browser, the game token, and catalog version 1.4.1 accepted;
  - Balloon World online: browse, hide one balloon, find one;
  - `/api/online-status` clean;
  - presence visible on the owner's nextendo.network account page.
  - Results reported with logs, nothing faked.
- Docs: `docs/NEXTENDO.md` (new), `docs/SMOO-PLUS-PORT.md` (SR-1.0.0), `docs/AI-HANDOFF.md`.

## Owner actions (Claude never does these)

- Create a Nextendo account (verified e-mail, linked Discord), register a **public** application on
  https://nextendo.network/developers with the loopback redirect `http://127.0.0.1/callback` and the scope
  `game.matchmaking` (optionally `identity`), and give Claude the client ID (public, not a secret).
- The live Balloon World test runs with the owner's account; nothing is published or pushed without the owner's say.

## State left by the 2026-11-30 session (for the next one)

- Branch `smoo-plus`, last commits (local only): c8082b4 (make codemod / modded library), 42e12a0 (Online + Player
  name menu), 2823993 (NVN texture handle 0), cf2af2f (docs). SMOO-Plus 0.6.0-pre works end to end (docs/SMOO-PLUS-PORT.md).
- Test copies: `~/sopr-test-100` (game 1.0.0, mods/SMOO-Plus 0.6.0-pre, data roots for client A) and `~/sopr-test-100b`
  (client B). No 1.4.1 test copy exists yet (Part B needs one; see above).
- Dev build of the code-mod path: `generated-mk/` and `build/mk/` in the checkout (git-ignored, ~1.7 GB; can be
  regenerated with `make codemod ...`; delete if space is needed). The checkout's `extracted` symlink was removed.
- The local SMOO server (0.5-pre) was run from the session scratchpad (`/tmp/claude-1000/...`, gone after a reboot);
  rebuild it from KleinTimmi/Smoo-Plus-Server tag 0.5-pre with `DOTNET_ROLL_FORWARD=Major` if needed.
- `/tmp` is a 24 GB tmpfs shared with other projects' sessions: when it is full, shell output is lost (write to a file
  under the home volume and read that).
