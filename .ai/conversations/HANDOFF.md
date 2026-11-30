# Agent Handoff
Last updated: 2026-11-30 19:36 CET by claude (Claude Opus 5.5, Claude Code, orchestrating opencode)

## Active Work
- **Nextendo client + SMOO-Plus SR-1.0.0, phase 1 done, phase 2 ready** (branch `smoo-plus`).
  - Last session: [sessions/2026-11-30/193616-claude-nextendo-phase1-orchestration.md](sessions/2026-11-30/193616-claude-nextendo-phase1-orchestration.md)
  - Status and ordered next steps: `docs/NEXTENDO.md` → "Progress" → "Next".
  - Worker model now `opencode-go/deepseek-v4.1-flash#max` (owner, 19:40; the old one went away). W-E (B1 DNS,
    `~/sopr-wk/briefs/we-dns.md`) and W-F (ssl wiring, `wf-ssl.md`) launched 19:44 in their clones.

## Recent Completions
- [2026-11-30 claude] 39cf764 gen.py: SR-1.0.0 `bl backup` calls via rt_dispatch (+ Makefile subsdk0); SR client connects to a local server #bugfix
- [2026-11-30 claude/opencode W-D] 3e0602d smoo.it server picker (Mods > Online > Server; keyboard prefill) #feature
- [2026-11-30 claude/opencode W-C] 1e96f3e TLS client layer on vendored Mbed TLS 3.6.8 + Nextendo pinned roots #feature
- [2026-11-30 claude] 69ba54d SR-1.0.0 is a known code mod; mods log names the game version #feature
- [2026-11-30 claude/opencode W-A] 99470b1 SR-1.0.0 patch-site manifest (39 sites) #feature
- [2026-11-30 claude/opencode W-B] 5a9177e ODYSSEY_TRACE_IPC + ssl trace stub #feature
- [2026-11-30 claude] Findings: update is display 1.3.0 (Nextendo wants 1.4.1); game doesn't verify the id_token; smoo.it = vanilla servers #investigation
- [2026-11-30 claude] Handoff: docs/NEXTENDO.md plan + pointers in AI-HANDOFF/SMOO-PLUS-PORT (4851411); .ai/ bootstrapped #docs
- [2026-11-30 claude] SMOO-Plus 0.6.0-pre port, two clients, menu, make codemod (625047c..c8082b4) #feature

## Pending Decisions
- smoo.it: the owner OK'd ONE short live session (19:40), after the local two-client test.
- Owner actions: Nextendo account + app client ID; a 1.4.1 update dump (current one is 1.3.0).

## Key Context
- Read `docs/AI-HANDOFF.md` first (rules: no push/publish, never the owner's install/saves). **Owner has no Steam Deck.**
- **Claude orchestrates opencode:** code changes go to workers (briefs in `~/sopr-wk/briefs/`, one remote-less clone
  per worker in `~/sopr-wk/<task>`, `opencode run -m <model> --auto -f <brief>`); Claude reviews every hunk, re-runs
  the tests, merges (`git diff` → `git apply -3`; keep the Makefile CRLF), commits locally. Workers also edit `.ai/`
  on their own — don't merge those.
- Test copies: `~/sopr-test-141` (updated game, 1.3.0; app built with `B=~/sopr-test-141/build DEPS=~/sopr-test-141/deps
  SHADERC=-lshaderc_shared`; 100% save master `save-complete/`), `~/sopr-test-sr-a`/`-b` (SR-1.0.0 on 1.0.0; run from
  the checkout with `ODYSSEY_GAME_LIB=$PWD/build/sr/odyssey_game.so`), `~/sopr-test-100`/`-100b` (0.6.0-pre).
- SR build: `GEN=generated-sr B=build/sr`; `make codemod`/`codemod-libs` need a temporary `extracted` link in the
  checkout to `~/sopr-test-100/extracted` (remove it after: it makes the checkout a dev data root).
- After a `tools/gen.py` change the library id changes: rebuild the app too, and the 1.4.1 copy rebuilds its game code
  (~13 min) on its next start.
- Local servers: port 1027 = previous session's Smoo-Plus-Server 0.5-pre (pid 2484641); this session's Sanae6 server on
  127.0.0.1:1031 from the session scratchpad. `/tmp` is a shared 24 GB tmpfs.
