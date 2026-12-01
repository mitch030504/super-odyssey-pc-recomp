# 2026-12-01 14:19 CET - claude (Opus 5.5, profile 4): SMOO-Plus on macOS

Owner: "does everything work on the macos build as well" -> "why didnt you just add support for macos instead?" ->
"i need it to work with macos".

## Done
- macOS CI on pr/smoo-plus (8a2a2f3): compile-check + DMG green (run 46640953395).
- W-AH bca4214 (pushed to pr/smoo-plus and ci/pr3-smoo-plus; fork line 36d7ee2): macOS = NEEDS_OS up front (no wasted
  mod build). Superseded by the macOS support below.
- W-AI 756a1f9 (in ~/sopr-wk/wai-macos, pushed only to ci/pr3-macos): Mach VM plat_share/alias/unalias, codemod_runs_on
  Windows+macOS = alias64k builds, renderer.m tex_handle_live, bundle ships data/mods/smoo-plus, mac_alias_test +
  test-mac-native in macos-build.yml compile-check. Dropped its gamelib.c Mach-O change: upstream main already has it
  (a0e3156, #212/#215; upstream main = 1.1.0 + that fix only).
- CI 46651092870: macOS runtime compiles, DMG builds; mac_alias_test FAIL at "reserve the guest window".
- Probe (ci/macos-probe, runs 46651590070, 46652969802; never merge): Apple Silicon reserves 0xFC0000000-0x1000000000
  and 0x1000000000-0x7000000000 (KERN_NO_SPACE) on macOS 15.8 and 26.7; upstream's window 0x7000000000-0x7320000000 is
  fine; PR #224's 0x6FFF000000 start is not -> the macOS app can't start with #224 (switch on or off). macOS 26 malloc
  also reserves ~12 GB chunks at 0x768000000-0xd68000000 (probably random). Free 16 MB slots on both: 0x3ff000000..
  0x6ff000000, 0xdff000000, 0xeff000000.

## Then
- W-AJ: macOS rtld slot (see HANDOFF). Commit a288a87 (wai-macos). CI ci/pr3-macos: macOS compile-check incl.
  test-mac-native 43 checks 0 failed ("rtld slot: 0xeff000000"), DMG ok (46659647423); Linux + Windows ok, Windows native
  win_alias 27, bsd reboot 7, fs 42 (46659650503).
- PR #224: bca4214 + 756a1f9 + a288a87 squashed into 785576a (tree identical to a288a87), pushed with
  --force-with-lease to pr/smoo-plus (+ ci/pr3-smoo-plus); body updated. No reviews existed.
- Fork line (local smoo-plus): cherry-picked 756a1f9 -> 8041dc0, a288a87 -> 73b33ca (conflicts: Makefile comment line,
  docs/smoo-plus.md is PR-only - removed); merged upstream main (6c506ad, Mach-O lib_file_ok); docs faae3cd. Local tests:
  test-codemod x2, codemod-os 99, bsd 83, hostfs 46; Linux in-game smoke with the mod (rtld 0x6fff000000, 11 aliases).
  Pushed only to ci/smoo-plus-macos.
- Memory: support-all-platforms (feedback).

## Not verified
Any play on a Mac (no Mac; GitHub runners can't hold game files). Only: compile, DMG, native memory/alias/reservation
test on CI (macOS 15 arm64), the address-space probe on 15.8 and 26.7.
