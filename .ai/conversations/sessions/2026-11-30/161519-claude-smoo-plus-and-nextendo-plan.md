---
agent: claude (Claude Opus 5.5, Claude Code; drafting by opencode deepseek workers)
started: 2026-11-29 (catch-up file written 2026-11-30 16:15 CET)
task: SMOO-Plus port to the recomp, Nextendo/SMOO-latest feasibility, approved plan, handoff
tags: [#feature, #bugfix, #plan, #docs, #setup]
---

## Summary
Ported the official SMOO-Plus 0.6.0-pre `subsdk4` into the recomp as a lifted fourth guest module (game 1.0.0, Linux),
with LibHakkun's OS edges emulated and the mod's patch sites compiled as live checks. Two recomp clients play together
on a local Smoo-Plus-Server 0.5-pre. Then researched the owner's follow-up (latest SMOO-Plus commit, Nextendo Network)
and wrote the approved plan `docs/NEXTENDO.md`. Session ended on low quota before implementing it.

## Files Created/Modified (commits on branch `smoo-plus`, local only)
- 625047c networking HLE (bsd:u/bsd:s, sfdnsres, nifm online behind `online`)
- ebbaafd code mods: subsdk4 as 4th module; 7d56bc8 live sites (`gen.py --sites`, `runtime/codemod_sites.c`)
- 656fbdb runs and connects (rtld list, svc 0x74/0x75, trampolines, `--br-all`, NVN/nifm/swkbd host bodies, romfs dirs)
- 9539482 rtld symbol lookup order (sdk `_ZdlPvm` → main's delete) + per-install online account id, `ODYSSEY_PLAYER_NAME`
- cf2af2f docs; 2823993 `runtime/nvn/vulkan/exec.c` texture handle 0 (`tex_handle_live`)
- 42e12a0 `runtime/settings.c/.h`, `services/acc.c`, `ui/menu.mm`, `tests/settings_player_name_test.c` (Online + Player name)
- c8082b4 `Makefile` (`make codemod`, one modded library), `runtime/codemod.c` (id check via gamelib_id, manifest via
  rt_resource), `tools/gamelib_entry.c`, `tools/codemod_hash_manifest.py`, `tests/codemod_test.c`
- 4851411 `docs/NEXTENDO.md` (new), `docs/AI-HANDOFF.md`, `docs/SMOO-PLUS-PORT.md`
- This bootstrap: `.ai/*`, agent configs (`CLAUDE.md`, `AGENTS.md`, `codex.md`, `.github/copilot-instructions.md`)

## Decisions Made
- See `.ai/conversations/decisions/` (2026-11-29 port approach; 2026-11-30 SR-1.0.0; 2026-11-30 Nextendo client).

## Issues/Blockers Found
- Worker issues seen: ignored worktrees early; out-of-scope edits/boots; quiet regressions (aniso static, overwritten
  text). Background opencode CLI runs can't receive messages (abort and finish by hand).
- `/tmp` tmpfs filled up (other projects' sessions); removed only this project's `/tmp/w4x` (2.2 GB).
- Unverified: SMOO-Plus with the mod held frames (0-29/10 s in one run), twists/gamemodes untested, Windows/macOS code
  mods off (no alias mapping), player-facing gamebuild of the modded library (`.refs/parked/w2b-gamebuild-setup.diff`).

## What's Next
- `docs/NEXTENDO.md`: B0 trace spike (needs a 1.4.1 test copy, read-only from the NSP + update) and A1-A2 in parallel.
- Owner: Nextendo account + public app (`game.matchmaking`), hand over the client ID.

## References
- docs/AI-HANDOFF.md, docs/SMOO-PLUS-PORT.md, docs/NEXTENDO.md (with its source links: wiki.nextendo.network/integration,
  the signed catalog, git.nextendo.network/NextendoNetwork, github.com/Vnnc1/MK8-online docs/en/log/nextendo.md,
  github.com/SMOO-Plus/SMOO-Plus releases/compare, github.com/KleinTimmi/Smoo-Plus-Server)
