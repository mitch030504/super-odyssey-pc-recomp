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
| Regional-coin sync | not verified (no coin collected at map positions) | — | — |
| Play-test: six-kingdom tour, SR connected | done be74558 (no crash) | claude | 2026-11-30 |
| Release: player's gamebuild makes the mod's library (W-L) | running at handoff | W-L (opencode MCP) | 2026-11-30 |
| Release: Windows / macOS code mods (alias mappings) | pending | — | — |
| Cross-play with Ryujinx / Switch on one server | pending (owner) | — | — |

## Blockers
- None for SMOO on Linux. Live smoo.it sessions need the owner's OK each time.

## Key Decisions
- Nextendo dropped, code removed → `decisions/2026-11-30-nextendo-dropped.md` (supersedes `2026-11-30-nextendo-client.md`)
- SMOO co-op on smoo.it servers → `decisions/2026-11-30-smoo-it-servers.md`
- SMOO-Plus → SR-1.0.0 (0.6.0-pre stays) → `decisions/2026-11-30-smoo-plus-sr-1.0.0.md`
- SMOO-Plus port approach → `decisions/2026-11-29-smoo-plus-port.md`
