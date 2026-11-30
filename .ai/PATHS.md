# Key Paths

## Application Code
- `runtime/` — the native runtime: `main.c` (boot), `kernel.c` (SVCs, threads, memory), `loader.c` (NSO loading,
  relocation, symbol resolution), `dispatch.c` (guest calls, HLE slots, trampolines), `settings.c/.h`, `gamelib.c`,
  `gamebuild.c` (game code built on the player's PC), `mods.c` (romfs/exefs mods), `paths.c`, `updater.c` (HTTPS per platform)
- `runtime/services/` — IPC services: `acc.c` (account), `am.c`, `bsd.c` (sockets), `sfdnsres.c` (DNS), `fs.c`, `time.c`, ...
- `runtime/hle/` — HLE overrides: `nifm.c`, `swkbd.c`, `input.c`, `nvn_boot.c`, `odyssey_*.c` (game hooks)
- `runtime/nvn/` — NVN emulation (`cmdbuf.c`, `objects.c`), `vulkan/` backend (`exec.c`, `device.c`), `maxwell/` shader translator
- `runtime/ui/` — ImGui menus (`menu.mm`, `option_rows.mm`, `osk.mm`, `setup.mm`), translations `lang/`
- Code mods: `runtime/codemod.c/.h` (known-mod table, ids), `codemod_sites.c` (live sites), `rtld.c` (LibHakkun's OS edges),
  `codemod_modules.c`, `gamelib_codemod.h`
- `runtime/platform/` — `linux.c`, `windows.c`, `macos.c` (incl. shared/alias mappings on Linux)
- `tools/` — `gen.py`, `lifter.py`, `analyze.py`, `nso.py` (the recompiler), `mod_sites.py` (code-mod manifests),
  `codemod_base.py`, `codemod_hash.py`, `codemod_hash_manifest.py`, `gamelib_entry.c`, `deck_dev.sh`, `release.sh`
- `data/mods/smoo-plus/0.6.0-pre.json` — SMOO-Plus 0.6.0-pre live-site manifest
- `third_party/` — imgui and other vendored libraries

## Configuration
- `Makefile` — build (CRLF!), `GEN=`/`B=`/`DEPS=` variables, test targets, `codemod`/`codemod-libs`
- `recomplauncher.json` — launcher metadata
- Settings at run time: `settings.ini` in the data root (`runtime/settings.c`); test switches `ODYSSEY_*`

## Tests
- `tests/` — C unit tests: `bsd_test.c`, `codemod_test.c`, `codemod_sites_test.c`, `codemod_os_test.c`,
  `settings_player_name_test.c`, `switch2_rumble_test.c`; Python tests in `tools/test_*.py`
- `.refs/check_vanilla.sh` (git-ignored) — vanilla generated code byte-identity check

## Reference Documents (current)
### Brief / Plans
- `docs/AI-HANDOFF.md` — authoritative brief for AI agents (goals, state, loop, rules)
- `docs/NEXTENDO.md` — approved plan (2026-11-30, not started): Nextendo client + SMOO-Plus SR-1.0.0
- `docs/SMOO-PLUS-PORT.md` — SMOO-Plus port design + status
- `docs/PRIORITY-TEST-QUEUE.md`, `docs/POST-029-TEST-PLAN.md` — test queues
### Engineering
- `docs/ENGINEERING-NOTES.md`, `docs/OPTIMIZATIONS.md`, `docs/CPU-BASELINE.md`, `docs/improving-cpu-performance.md`,
  `docs/perf-plan-heavy-views.md`, `docs/high-fps-smoothness.md`, `docs/FOG-READBACK.md`, `docs/POISON-READBACK.md`,
  `docs/gmem-windowed-import.md`, `docs/HUD-QUALITY.md`, `docs/EXPERIMENTAL-UPSCALERS.md`, `docs/fsr4-steam-deck.md`
### Bugs / investigations
- `docs/BUGS.md`, `docs/CRASH-REPORTS.md`, `docs/crash-*.md`, `docs/issue-160-investigation.md`, `docs/death-screen-114.md`,
  `docs/collision-116-117.md`
### Guides
- `docs/BUILD-windows.md`, `docs/linux.md`, `docs/CAMERA-CONTROLS.md`, `docs/KINGDOM-TOUR.md`, `docs/PT-BR.md`
- `docs/release-notes-*.md` — per-release notes (history; latest is the highest version)
### Agent & Project Config
- `CLAUDE.md`, `AGENTS.md`, `codex.md`, `.github/copilot-instructions.md` — agent instructions (read docs/AI-HANDOFF.md + .ai/)
- `README.md`, `CONTRIBUTING.md`, `LICENSE` (MIT)

## Feature Specs / Plans
No spec directory: plans live in `docs/*.md` (e.g. `docs/NEXTENDO.md`) and `docs/AI-HANDOFF.md` §4 priorities.
Owner decisions are recorded in those docs and in `.ai/conversations/decisions/`.

## Local-only (git-ignored) working areas
- `.refs/` — reference sources/releases (SMOO-Plus source and release `x/`, parked diffs, check scripts)
- `build/`, `generated*/` — build outputs (`generated-mk/` + `build/mk/` = the code-mod dev build, ~1.7 GB)
- Test copies (outside the repo): `~/sopr-test-100` (game 1.0.0 + SMOO-Plus), `~/sopr-test-100b` (2nd client)

## Agent Handoff
- `.ai/` — Cross-agent conversation bridge (this system)
- `.ai/conversations/HANDOFF.md` — Agent activity and current state
- `.ai/conversations/LOG.md` — Full activity history
- `.ai/conversations/decisions/` — Owner/architecture decisions
