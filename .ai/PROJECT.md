# Project: Super Odyssey PC Recomp

## Overview
A static recompilation of Super Mario Odyssey (Nintendo Switch) into a native PC program for Windows, Linux and the
Steam Deck, and macOS. The game's ARM64 code is lifted to C at build time from the player's own game files; the Switch
OS (HLE services and kernel) and the NVN graphics API (on Vulkan, or Metal on macOS) are emulated by the runtime. No
game code or assets ship with the app. The owner provides the hardware and does the play testing. The current extra
track (branch `smoo-plus`) is online play: SMOO-Plus SR-1.0.0 (a mod lifted as a 4th guest module). Nextendo was
dropped (owner, 2026-11-30).

## Tech Stack
- **Languages:** C (runtime, generated game code), Objective-C++ `.mm` (ImGui menus), Python 3 (lifter/generator in
  `tools/`, venv in `tools/venv`, capstone), shell/PowerShell (packaging).
- **Graphics:** Vulkan (Windows/Linux), Metal/MoltenVK (macOS), shaderc; Maxwell shader translator in `runtime/nvn/maxwell`.
- **Libraries:** SDL3 (window, input, audio), FFmpeg (videos), zstd, ImGui (`third_party/imgui`), VMA.
- **Build:** GNU Make (Makefile has **CRLF** line endings), clang/lld; MSYS2 UCRT64 on Windows; AppImage on Linux.
- **Game versions:** 1.4.1 is the tuned one; 1.0.0 runs too (and is required by SMOO-Plus).

## Architecture
`tools/gen.py` + `lifter.py` lift each NSO module (main, subsdk0, sdk; optional code mod subsdk4) to C chunks, built into a
separate game library (`odyssey_game.<ext>`, id = GAMELIB_ID) next to the app. Guest address = host address; `rt_dispatch`
calls by guest address. The runtime (`runtime/`) holds the kernel (`kernel.c`), IPC services (`runtime/services/`),
HLE overrides (`runtime/hle/`), the NVN emulation and Vulkan backend (`runtime/nvn/`), and the UI (`runtime/ui/`).
Players' machines generate and compile the game code themselves (`runtime/gamebuild.c`).

## Key Documents
| Document | Path | Purpose |
|----------|------|---------|
| AI handoff brief (authoritative) | `docs/AI-HANDOFF.md` | Owner's goals G1-G6, state, priorities, build/test loop, **rules** |
| SMOO-Plus port | `docs/SMOO-PLUS-PORT.md` | Design and status of the code-mod (SMOO-Plus) port; "SR-1.0.0" = current |
| Engineering notes | `docs/ENGINEERING-NOTES.md` | Runtime internals, test switches |
| Optimizations | `docs/OPTIMIZATIONS.md` | Performance work with numbers |
| README | `README.md` | Users' guide, building from source, how it works |

## Conventions
- Rules from `docs/AI-HANDOFF.md` §7: nothing pushed or published without the owner's say-so; never touch the owner's
  real install (`~/.local/share/power-moon-recomp`) or saves (use test copies); no system changes or sudo (Deck too);
  don't edit another agent's checkout; platform defaults switchable by env var; report results with numbers.
- G5: 1:1 with the Switch; enhancements optional and **off by default**. Vanilla generated code must stay byte-identical
  (`.refs/check_vanilla.sh`).
- Comments: plain English, say why. Test switches are `ODYSSEY_*` env vars.
- Commits: local only, end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` (Claude).
- Owner's workflow: Claude orchestrates opencode deepseek workers (`mistral/deepseek-v4-1-flash-1017`, max effort),
  reviews every hunk, builds/tests/commits.

## How to Run
- Generate + build (Linux): `make gen` (needs `extracted/` game files) then `make -j28 ... all`; code mod:
  `make codemod CODEMOD=<subsdk4> SITES=data/mods/smoo-plus/<ver>.json`.
- Run a test client: `ODYSSEY_DATA_ROOT=<test copy> ODYSSEY_NO_CONFIG=1 build/.../SuperOdysseyRecomp`.
- Tests: `make test-bsd test-codemod-sites test-settings-player-name test-smooit test-ssl-trace`,
  `SMOO_RELEASE=... make test-codemod` (SR: add `CODEMOD_EXPECT="SMOO-Plus SR-1.0.0"`), `sh tools/smoo/sync_test.sh <out>`,
  `CODEMOD_RELEASE=... CODEGAME=... make test-codemod-os`, `sh .refs/check_vanilla.sh` (expects 0 differing files).
- Steam Deck fast loop: `tools/deck_dev.sh [bench <name>|full]`. Windows: `docs/BUILD-windows.md`.

## How to Deploy
Releases via `tools/release.sh` / `make dist` (Windows zip), AppImage (Linux), dmg (macOS). Only with the owner's say-so.
