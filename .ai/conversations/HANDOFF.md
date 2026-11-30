# Agent Handoff
Last updated: 2026-11-30 16:15 CET by claude (Claude Opus 5.5, Claude Code)

## Active Work
- **Nextendo client + SMOO-Plus SR-1.0.0** — approved plan, nothing implemented yet.
  - Last session: [sessions/2026-11-30/161519-claude-smoo-plus-and-nextendo-plan.md](sessions/2026-11-30/161519-claude-smoo-plus-and-nextendo-plan.md)
  - Status: plan in `docs/NEXTENDO.md`; start with B0 (trace spike, needs a 1.4.1 test copy) and A1-A2 in parallel.
  - Blocker: live Nextendo tests wait for the owner's account + registered app client ID. Low quota ended the session.

## Recent Completions
- [2026-11-30 claude] Handoff: docs/NEXTENDO.md plan + pointers in AI-HANDOFF/SMOO-PLUS-PORT (4851411); .ai/ bootstrapped #docs
- [2026-11-30 claude] Feasibility: Nextendo admission (signed catalog: SMO exact 1.4.1; dev portal public app with game.matchmaking) and SMOO latest commit (ruled out) #plan
- [2026-11-30 claude] `make codemod` builds the modded library; runtime accepts it (codemod.c id check used GAMELIB_ID "dev"; manifest via rt_resource) (c8082b4) #feature
- [2026-11-30 claude] Menu: Online toggle + Player name (settings player_name), worker draft fixed (42e12a0) #feature
- [2026-11-30 claude] NVN texture handle 0 is real when the pool has texture 0: SMOO-Plus ImGui menu shows (2823993) #bugfix
- [2026-11-30 claude] Two recomp clients see each other on a SMOO-Plus server: rtld symbol order + per-install online id (9539482) #feature
- [2026-11-30 claude] SMOO-Plus 0.6.0-pre runs in the recomp and connects (656fbdb); live sites (7d56bc8); 4th module (ebbaafd); networking HLE (625047c) #feature

## Pending Decisions
- None open. Owner actions pending: Nextendo account + app registration (see `docs/NEXTENDO.md` "Owner actions").

## Key Context
- Read `docs/AI-HANDOFF.md` first; its rules are non-negotiable (no push/publish, never the owner's install/saves).
- Owner wants opencode deepseek workers (`mistral/deepseek-v4-1-flash-1017`, max effort) to draft; Claude reviews
  every hunk (workers drift out of scope and leave quiet regressions), builds, tests, commits locally.
- Test copies: `~/sopr-test-100` (1.0.0 + mods/SMOO-Plus), `~/sopr-test-100b`. No 1.4.1 test copy yet.
- `/tmp` is a 24 GB tmpfs shared with other projects' sessions; when full, shell output is lost.
- The local SMOO 0.5-pre server ran from the session scratchpad (gone after reboot); rebuild from KleinTimmi/Smoo-Plus-Server 0.5-pre.
- Nextendo code is PolyForm Shield: reference only, write our own; Nextendo roots/fingerprints are in the integration guide.
