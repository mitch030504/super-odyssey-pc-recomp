# Current Plan

## Active Work
**SMOO-Plus SR-1.0.0 only** (branch `smoo-plus`, local commits). Owner 2026-11-30 ~21:00: Nextendo dropped and its code
removed (491d1be); SMOO priorities, in order: first-boot crash, checkpoint / regional-coin sync, play-test polish,
release readiness.
- Status + test setup: `docs/SMOO-PLUS-PORT.md` → "SR-1.0.0". Background: same file, design + 0.6.0-pre status.
- Owner decisions: SMOO co-op on smoo.it servers (ask before any live session); Claude orchestrates opencode workers
  **through the opencode MCP** (delegate_task with cwd = a remote-less clone in `~/sopr-wk/<task>`); no Steam Deck.

## Task Status
| Task | Status | Agent | Date |
|------|--------|-------|------|
| SMOO-Plus 0.6.0-pre port, two clients, menu, `make codemod` | done | claude | 2026-11-30 |
| SR-1.0.0 manifest, known mod, backup-call fix, smoo.it picker | done | claude + workers | 2026-11-30 |
| Two SR clients on a local server; one smoo.it session | done | claude | 2026-11-30 |
| Nextendo client (B1-B4) | **removed** (owner) 491d1be | claude | 2026-11-30 |
| SR first boot without a save (mod's NULL read) | done 626bec2 (gen.py wrapper + smoo_fixes.c) | claude | 2026-11-30 |
| Checkpoint sync between two SR clients | done 1c63196 (`tools/smoo/sync_test.sh`) | claude | 2026-11-30 |
| Regional-coin sync | done: Linux -> Windows in Cascade (packets + B's event log) | claude | 2026-12-01 |
| Play-test: six-kingdom tour, SR connected | done be74558 (no crash) | claude | 2026-11-30 |
| Release: player's gamebuild makes the mod's library (W-L) | done cf30f3f | W-L + claude | 2026-11-30 |
| smoo.it by name (DNS byte order) | done e447376, live on piplup.smoo.it | claude | 2026-11-30 |
| Forks: SMOO-Plus sr-1.0.0-recomp, LibHakkun recomp-win-alias, recomp ci/smoo-plus CI | done | claude | 2026-11-30 |
| Fork build as a known code mod (W-N) | done 01f9531 | W-N + claude | 2026-11-30 |
| Windows code mods: placeholders + section views (W-M) | done f9fa948 | W-M + claude | 2026-11-30 |
| Windows: official SMOO builds refused, not crashing (W-Q) | done e4d03f2 | W-Q + claude | 2026-11-30 |
| Windows under Proton-GE: build (llvm-mingw), vanilla boot, official-SR crash found | done (2-3 FPS = Wine, upstream same) | claude | 2026-11-30 |
| Packaged builds: code mod's sdk HLE bodies (W-R) | done 45d63c1; verified under Proton | W-R + claude | 2026-12-01 |
| fs: close guest files' host handles (W-S) | done b81f58d | W-S + claude | 2026-12-01 |
| Windows: SMOO fork build plays under Proton (NVN, connect, Cap Kingdom, settings rewrite) | done (CI zip of b81f58d) | claude | 2026-12-01 |
| Windows + Linux SMOO clients on one server | done (local server; see each other) | claude | 2026-12-01 |
| Mod lib id covers the HLE_FUNC list (W-T) | done 03d3f73 | W-T + claude | 2026-12-01 |
| "Restart game": hang on a blocked socket (W-W), Linux heap crash incl. vanilla (W-X), mod not back (W-Y), fs handles (W-V), overrides (W-AA) | done 0f74aa3 d40c2bd e700a03 a5f0126 47c6b15; verified Linux + Windows | workers + claude | 2026-12-01 |
| Windows players' build: slim zig lacked stdio.h for a mod's *_sites.c (W-Z) | done 6f70308; player-built root under Proton | W-Z + claude | 2026-12-01 |
| Linux AppImage players' build with the mod (fresh root) | done (CI of b81f58d) | claude | 2026-12-01 |
| Cross-play Windows + Linux with a restart; live smoo.it Windows + Linux | done (piplup.smoo.it:1028) | claude | 2026-12-01 |
| Release: macOS code mods | pending (off) | — | — |
| Shipped zig under Wine/Proton (NtLockFile) (W-U) | done 575f56e (zig clang + zig cc's flags, byte-identical objects) | W-U + claude | 2026-12-01 |
| Proper fork: own app SMOO 1.1.0.1, upstream 1.1.0 merged, fork main, releases | done f4c270f, v1.1.0.1, sr-1.0.0-recomp.1 | W-AC + claude | 2026-12-01 |
| Multiplayer optional (one switch, off) + upstream PRs #222/#223/#224 | done 2e2630b; PRs open, awaiting review | workers + claude | 2026-12-01 |
| Cross-play with Ryujinx / Switch on one server | pending (owner) | — | — |

## Blockers
- None for SMOO on Linux or Windows (Proton). Live smoo.it sessions: standing owner permission (2026-11-30 21:41).

## Key Decisions
- Nextendo dropped, code removed → `decisions/2026-11-30-nextendo-dropped.md` (supersedes `2026-11-30-nextendo-client.md`)
- SMOO co-op on smoo.it servers → `decisions/2026-11-30-smoo-it-servers.md`
- SMOO-Plus → SR-1.0.0 (0.6.0-pre stays) → `decisions/2026-11-30-smoo-plus-sr-1.0.0.md`
- SMOO-Plus port approach → `decisions/2026-11-29-smoo-plus-port.md`
