---
agent: claude (Claude Opus 5.5, Claude Code; orchestrating opencode workers through the opencode MCP)
started: 2026-11-30 ~20:45 CET
ended: 2026-11-30 21:35 CET (handoff written; W-L still running)
task: continue Nextendo phase 2 → owner switched to SMOO-only: remove Nextendo; SR first-boot crash; sync; play-test; release
tags: [#refactor, #bugfix, #test, #docs, #feature]
---

## Summary
Started on the Nextendo plan (W-H review, B0b trace, startup + menu worker W-K via the opencode MCP). At ~21:00 the
owner said to drop Nextendo and focus on SMOO, then chose "Remove it" for the committed code and all four SMOO items.
Stopped W-K (aborted), killed the CLI worker W-H (its clone `~/sopr-wk/wh-account` left unmerged), left the owner's
hand-played 1.4.1 trace game running. Reverted the six Nextendo commits, fixed SR-1.0.0's first-boot crash with a
narrow wrapper, verified checkpoint sync between two clients with a new repeatable test, toured six kingdoms with the
mod connected, and started W-L (player-facing gamebuild of the mod's library).

## Commits (branch smoo-plus, local only)
491d1be Nextendo removed · 626bec2 SR first-boot fix · 1c63196 checkpoint sync test · be74558 docs (tour, zsh input).
Uncommitted at handoff: .ai/ write-back (commit next).

## Details
- Removal: `git revert --no-commit 52641f0 0e9405f fdd4bd5 7e09751 9be747f 1e96f3e` (clean); kept 5a9177e (IPC/ssl
  trace switches). App builds; test-bsd 78, test-smooit, test-ssl-trace 30, test-settings-player-name,
  test-codemod-sites 45, test-codemod-os 23, test-codemod (0.6.0-pre; SR with CODEMOD_EXPECT) pass.
- First boot: SR's `SpeedbootLoad::getStageName` (inlined in updateProgressBar / updateTextElements) reads the first
  byte of `getNextStageName`'s NULL. gen.py `ORIGINAL_WRAPPERS_REL_BY_BUILD` (module-relative, key `sdk910d1` = SR
  subsdk4's embedded SDK version) wraps the import stub at +0x8cdc0 with `smoo_sr_next_stage_name`: NULL → empty string
  only for return addresses +0x1fc70 / +0x1fed4 (exeLoadStage at +0x1f4f8 relies on NULL). Fresh data root: loading
  screen 100% → new-game page, connected. check_vanilla 0.
- Sync: A placed on the Top-Hat Tower flag (obj381, 5711 5123 -2510) → "Checkpoint Get" (type 14) sent; Sanae6's server
  throws KeyNotFoundException for type 14 but broadcasts; B: event log "SrA got the checkpoint Top-Hat Tower".
  Coins: scenario 1 has none; scenario 2 warp + map positions: none collected (not verified).
- Tour: world warps Cap → Cascade, Sand, Wooded, Metro, Seaside, Luncheon with A every 60 frames (first-flight
  tutorial), ~59 FPS, no crash or socket error.
- B0b input.txt (previous session) was mangled by zsh's `:A` modifier: explains the "input doesn't reach 1.4.1" gap.

## Next
W-L: review, merge, real gamebuild run with SR on a test data root (vanilla library present / absent), boot it. Then
regional coins (live coin actor position), Windows/macOS alias mappings for code mods, menu/README text for players.

## References
docs/SMOO-PLUS-PORT.md "SR-1.0.0", .ai/conversations/decisions/2026-11-30-nextendo-dropped.md,
~/sopr-wk/briefs/wl-gamebuild.md, ~/sopr-wk/briefs/wl-parked-draft.diff.
