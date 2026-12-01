---
agent: claude (Claude Opus 5.5, Claude Code; orchestrating opencode workers through the opencode MCP)
started: 2026-11-30 21:41 CET (session 05161851, aisw profile 3); resumed 23:00 CET (session a08ddf89, profile 4)
ended: 2026-12-01 01:25 CET
task: SMOO-Plus: smoo.it live testing, SMOO-Plus fork, Windows build via the fork's CI tested under Proton-GE
tags: [#feature, #bugfix, #test, #docs, #deploy]
---

## Summary
Owner (21:41): more smoo.it live testing is fine; SMOO-Plus changes go in a fork; a Windows build is required (CI on
a fork, tested under Proton-GE Latest); orchestrate deepseek through the opencode MCP. Session 05161851 did the
forks, W-L/W-M merges, the DNS fix and packaging, then hit the usage limit at 22:32 CET with W-N and W-P running.
Both workers were killed at 22:32 ("server shut down"). Resumed at 23:00: W-P's findings recovered from its log,
W-N relaunched to finish, the vanilla Windows game-code build started under Proton with llvm-mingw clang.

## Commits (branch smoo-plus, local; also pushed to the fork's `ci/smoo-plus` for CI)
ab169e2 Windows links ws2_32 again · e447376 sfdnsres hostent byte order (servers by name) · cf30f3f players'
gamebuild makes the code mod's library (W-L + subsdk0 fix) · f9fa948 Windows code mods: placeholders + section views
(W-M) · eae4a78 packages ship data/mods/smoo-plus/*.json · ad86b14 docs (SMOO-PLUS-PORT.md "Forks, the players'
build and Windows").

## GitHub (owner's standing permission; nothing to origin or main)
- mitch030504/super-odyssey-pc-recomp: Actions on; `ci/smoo-plus` = this branch. Run 46515873141 (eae4a78) built the
  Windows zip with mod support and the manifests: unpacked at `~/sopr-test-win/app2`.
- mitch030504/SMOO-Plus `sr-1.0.0-recomp` (380f69d: SR-1.0.0 + first-boot NULL check + CI repairs + LibHakkun fork);
  `sr-1.0.0-ci` (tag + CI repairs only; not byte-identical to the official build).
- mitch030504/LibHakkun `recomp-win-alias` (ee22cec1): mapRoToRw picks a 64 KB-congruent RW alias.
- Fork build of the mod: `~/sopr-wk/smoo-fork-build/380f69d/SMOO-Plus-SR-recomp/` (subsdk4 sha256 fe0c76d5...).

## Live smoo.it
Two recomp SR clients on `piplup.smoo.it:1028` by name after e447376: they see each other, checkpoint A → B.

## W-P (zig under Wine) - killed before its report; findings from its log
- zig's cache locks its manifest with `NtLockFile(..., IoStatusBlock != NULL, ...)`; Wine 11's NtLockFile returns
  STATUS_NOT_IMPLEMENTED (0xC0000002) when the IO status block, key or APC is passed (`/tmp/claude-1000/wp-zig/
  locktest.c`, proof/locktest.log): zig reports `manifest_create Unexpected`. zig 0.16.0 and 0.17.1 fail the same way.
- Works under Wine: `zig clang` (no zig cache) with explicit `-isystem <zig>/lib/include -isystem
  <zig>/lib/libc/include/any-windows-any`; `zig lld-link` (the app's link step already uses it); llvm-mingw clang.
- Test workaround used: `ODYSSEY_CC=<llvm-mingw 20261117 UCRT clang.exe>` (= the supported MSYS2-clang source-checkout
  path; `~/sopr-test-win/llvm-mingw-ucrt`, sha256 checked against GitHub's digest).
- Open (owner): make the shipped zig compile work under Wine/Proton (e.g. `zig clang` with zig cc's flags).

## W-N (fork build as a known mod) - relaunched as run mx3teas7-10e62d
First run did manifest `data/mods/smoo-plus/SR-1.0.0-recomp.json` (39 sites, 2 self-writes, 0 unresolved: same as
SR-1.0.0), mod_sites RELEASES entry, codemod.c table entry, gen.py sha-keyed first-boot wrapper, docs paragraph;
test-codemod-sites passed. Second run: re-check, acceptance tests, the codemod build, check_vanilla.


## Resumed session results (2026-11-30 23:00 -> 2026-12-01)
- Windows game code under Proton: `ODYSSEY_CC=Z:\home\mitchell\sopr-test-win\llvm-mingw-ucrt\...\x86_64-w64-mingw32-clang.exe`
  (vanilla 421 files / 478 s). Boots, 2-3 FPS; upstream v1.0.8 (app108, root108) 1.4-1.5 FPS; fsync same; perf: ~0.2
  core busy -> a wait under Wine, pre-existing.
- Official SR-1.0.0 on Windows: `FATAL: svc 0x74: no alias ...` (random 4 KB alias) -> W-Q e4d03f2 (MOD_CODE_NEEDS_OS).
- W-N merged 01f9531 (CI 46530496344: windows ok; linux failed on AppImage-runtime curl 618 -> rerun requested).
- Fork build on Windows (app3 = CI zip of 01f9531, root `~/sopr-test-win/root`, mods/SMOO-Plus-SR-recomp; official
  mod moved to `~/sopr-test-win/mods-aside`): 11 RW aliases map, trampolines resolve, then SDK abort (nvos InitCheck).
  Root cause: gen.py's HLE_FUNC list for a code mod's sdk walks ../runtime (checkout only) -> empty in every package
  (Windows/AppImage/macOS). Proof: llvm-objdump of the Windows DLL's f_70042f05ec_original = lifted body.
- Same fork build on Linux with W-N's checkout-built library (`~/sopr-test-srf`, HEAD app ~/sopr-test-141/build):
  Cap Kingdom, "1P Speedrun SR-1.0.0" HUD, connected to 127.0.0.1:1031.
- W-R (run mx3vxkn1-9d8c1c, clone ~/sopr-wk/wr-hlefuncs, brief ~/sopr-wk/briefs/wr-hlefuncs.md): ship
  gamelib-src/hle_funcs.txt, gen.py --hle-funcs, fail loudly; then CI + Proton re-test.
- /tmp was full (24 GB tmpfs, mostly other projects): freed this project's worker scratch; gh downloads via
  TMPDIR=~/sopr-test-win/tmpdl.

- W-R merged 45d63c1 (CI of ce7f1a4): the Windows-generated mod sdk's f_70042f05ec_original = hle_lookup_impl
  wrapper; fork boots on Windows (NVN, connect 127.0.0.1:1031, Cap Kingdom, mod HUD), 11-30 FPS after the first 2 min.
- Official SR-1.0.0 on Windows with that package: `[mods] ... can't run on Windows ...`, vanilla library, no crash.
- Next Windows crash: SDK nn::fs::DeleteFile abort 0x1f4002 when settings.byml existed: fs.c IFile had no on_close
  (host fds never closed; Windows can't delete an open file; upstream v1.0.8 the same). W-S merged b81f58d (on_close
  for IFile/IDirectory/IFileSystem/IStorage, busy/closed guard, EACCES -> TargetLocked, make test-fs-hostfs 29).
- CI of b81f58d (run 46542387455, both green): fork with settings.byml, 5 min, no crash, settings rewritten; libraries
  reused (fs.c isn't in GAMELIB_ID).
- Cross-play: Windows (app5) + Linux (`~/sopr-test-srf`, app `~/sopr-test-141/build-ws`) on 127.0.0.1:1031: modlog
  shows each receiving the other's Player Connect; Linux screenshot shows "SrWin connected", name tag, "2P Speedrun".
- Docs 02ecbe2, ce7f1a4.

## Next
- Small: add tools/hle_funcs.py to the Makefile's GAMELIB_SRCS and the HLE_FUNC list's hash to the mod library id
  (a runtime HLE_FUNC change must rebuild players' mod libraries). Changes GAMELIB_ID: test libraries rebuild.
- Owner: zig under Wine/Proton for the shipped compile (recommend leaving it; real Windows unaffected).
- Live smoo.it session with a Windows client (allowed), regional-coin sync, macOS code mods (off).
- In-place reboot drops fs sessions without on_close (fd leak until exit; not a crash).
