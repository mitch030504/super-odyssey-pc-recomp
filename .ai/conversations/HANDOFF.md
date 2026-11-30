# Agent Handoff
Last updated: 2026-11-30 20:46 CET by claude (Claude Opus 5.5, Claude Code, orchestrating opencode)

## Active Work
- **Nextendo client + SMOO-Plus SR-1.0.0, phase 2 in progress** (branch `smoo-plus`, local commits only).
  - Last session: [sessions/2026-11-30/204421-claude-nextendo-phase2.md](sessions/2026-11-30/204421-claude-nextendo-phase2.md)
  - Status and ordered next steps: `docs/NEXTENDO.md` → "Progress (third session)" → "Running / next".
  - **Still running at handoff:** worker W-H (account client, brief `~/sopr-wk/briefs/wh-account.md`, clone
    `~/sopr-wk/wh-account`, log `~/sopr-wk/wh-account.log`): review every hunk, merge onto HEAD, test, commit.
  - **Owner was playing the B0b trace by hand** (1.4.1 test copy, tracing on; log copied to
    `~/sopr-test-141/runs/b0b/interactive.log` when the game exits, else read `~/sopr-test-141/SuperOdysseyRecomp.log`):
    pull the services, `[dns]` names and `[ssl]` lines around talking to Luigi / choosing online.

## Recent Completions
- [2026-11-30 claude/opencode W-J] 52641f0 import keeps `control.nacp` (+ `--extract-control-nacp`); update = 1.3.0 #feature
- [2026-11-30 claude/opencode W-G] 0e9405f HTTPS layer (curl config on stdin / WinHTTP) + Ed25519-signed catalog #feature
- [2026-11-30 claude/opencode W-I] fdd4bd5 `acc` RS256 id_token with nnex, per-install key, provider hook #feature
- [2026-11-30 claude] 17790f1 SR-1.0.0 crashes on a first boot without a save (mod bug); test notes #docs
- [2026-11-30 claude/opencode W-F] 7e09751 real `ssl` service on tls.c over the guest socket #feature
- [2026-11-30 claude/opencode W-E] 9be747f DNS redirection + `nextendo` setting #feature
- [2026-11-30 claude] A6: two SR-1.0.0 clients see each other on the local server; one smoo.it live session OK #test
- [2026-11-30 claude] f2953d7 docs left over from the second session #docs
- [2026-11-30 claude] 39cf764 gen.py: SR-1.0.0 `bl backup` calls via rt_dispatch (+ Makefile subsdk0) #bugfix
- [2026-11-30 claude/opencode W-D] 3e0602d smoo.it server picker #feature
- [2026-11-30 claude/opencode W-C] 1e96f3e TLS client layer on vendored Mbed TLS 3.6.8 + pinned roots #feature
- [2026-11-30 claude] 69ba54d / 99470b1 / 5a9177e SR-1.0.0 known mod, manifest, IPC/ssl trace #feature
- [2026-11-30 claude] SMOO-Plus 0.6.0-pre port, two clients, menu, make codemod (625047c..c8082b4) #feature

## Pending Decisions
- smoo.it: the one approved live session is used up; ask the owner again before any other.
- Owner actions: Nextendo account + public app client ID; a real 1.4.1 update dump (the owner's is 1.3.0).

## Key Context
- Read `docs/AI-HANDOFF.md` first (rules: no push/publish, never the owner's install/saves). **Owner has no Steam Deck.**
- **Claude orchestrates opencode** (`opencode run -m 'opencode-go/deepseek-v4.1-flash#max' --auto -f <brief> "<task>"`,
  run in the clone): briefs in `~/sopr-wk/briefs/`, one remote-less clone per worker (`git clone <checkout>` then
  `git remote remove origin`); Claude reviews every hunk, `git add -A; git diff --cached --binary <base>` →
  `git apply -3 --index` in the checkout, keeps the Makefile CRLF, re-runs tests, commits locally. Never merge the
  workers' `.ai/`. Review catches so far: weak test fakes in ssl.c, Control NCA title match.
- **Any app run needs `ODYSSEY_DATA_ROOT`** (dev switches too): without it the app writes the default data folder
  `~/.local/share/super-odyssey-pc-recomp/` (created by mistake once this session; removed). The owner's real install
  is `~/.local/share/power-moon-recomp` - never touch it.
- Test copies: `~/sopr-test-141` (game update really 1.3.0; app `B=~/sopr-test-141/build DEPS=~/sopr-test-141/deps
  SHADERC=-lshaderc_shared`; 100% save master `save-complete/`, run copies in `runs/<name>/save` via `ODYSSEY_SAVE_DIR`;
  `extracted/control.nacp` placed), `~/sopr-test-sr-a`/`-b` (SR-1.0.0 on 1.0.0, each with a save and a warm shader
  cache; run from the checkout with `ODYSSEY_GAME_LIB=$PWD/build/sr/odyssey_game.so`; the app works in the data root,
  so screenshots land in `<root>/build/frames`), `~/sopr-test-100`/`-100b` (0.6.0-pre).
- Scripted input (`ODYSSEY_INPUT`) does not reach the 1.4.1 build's Update Notifications screen (works on 1.0.0);
  `ODYSSEY_DUMP_PAD=1` crashes on 1.4.1. Luigi positions: `docs/NEXTENDO.md`.
- Local servers: Sanae6 SmoOnlineServer on 127.0.0.1:1031 (scratchpad of session 6d35ab01; gone after a reboot),
  0.5-pre on 1027. `/tmp` is a shared 24 GB tmpfs.
