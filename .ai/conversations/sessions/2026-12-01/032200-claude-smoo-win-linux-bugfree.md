---
agent: claude (Claude Opus 5.5, Claude Code, aisw profile 4; orchestrating opencode workers through the opencode MCP)
started: 2026-12-01 03:22 CET (session a08ddf89, after the /goal "keep going until fully functional without bugs on windows and linux")
task: SMOO-Plus fully working on Windows (Proton-GE) and Linux: remaining bugs, player-path tests, soak tests
ended: 2026-12-01 08:05 CET
tags: [#bugfix, #test]
---

## Summary
Owner set /goal: "keep going until fully functional without bugs on windows and linux". Picked up the open items of
sessions/2026-11-30/230506-claude-smoo-windows-forks.md and hunted for more bugs with player-path tests.

## Workers (opencode MCP, model opencode-go/deepseek-v4.1-flash#max; briefs ~/sopr-wk/briefs/)
- W-T `wt-hleid` (clone ~/sopr-wk/wt-hleid): modded library id covers the HLE_FUNC list -> merged 03d3f73.
- W-U `wu-winezig`: Windows release compiles with `zig clang` + zig cc's flags under Wine only -> merged 575f56e
  (objects byte-identical to zig cc's).
- W-V `wv-fsreboot` (clone ~/sopr-wk/wv-fsreboot): fs_reset closes live IFile/IDirectory host handles -> merged a5f0126.
- W-W `ww-bsdreboot`: "Restart game" hang on a blocked socket + mods.c log separator -> merged 0f74aa3.
- W-X `wx-rebootheap`: host threads quiesced before backend_reset -> merged d40c2bd.
- W-Y `wy-modreboot` (first run stalled ~2 h with a partial diff, relaunched as wy-modreboot-2): loader host data
  reset on reboot -> merged e700a03. W-Z `wz-zigslim` (first run stalled, relaunched): slim zig headers -> 6f70308.
- W-AA `waa-overrides`: hle_override dedupe -> 47c6b15 (its audit: real callers register once per process; only a
  debug hook re-registered per boot, so W-Y's "FATAL after ~100 restarts" was overstated).

## Tests
- Linux AppImage (CI 46542387455, b81f58d), fresh root `~/sopr-test-lin/root` (no libraries): `--prepare` built the
  vanilla + fork-mod library with the bundled zig in 503 s; the mod library's f_70042f05ec_original calls
  hle_lookup_impl (W-R fix in the packaged generator); boot with the mod: Cap Kingdom 60 FPS, "Successful
  Connection" to 127.0.0.1:1031. (Screenshots need `<root>/build/` to exist: mkdir isn't recursive - test quirk.)
- **Bug found: "Restart game" hangs forever with SMOO-Plus connected** (Linux, checkout app + ~/sopr-test-srf,
  ODYSSEY_REBOOT_AT=1500): `[reboot] still waiting for 1 guest threads` for 120 s - the mod's recv thread blocked in a
  host recv() on a blocking socket; bsd.c's comments claim kernel_stop_threads calls bsd_reboot_stop first ("main.c's
  reboot_hooks") but that wiring never existed (625047c). -> W-W.
- Server kill/restart (second Sanae server on 127.0.0.1:1032, scratchpad srv1032): the mod logs "Receiving Packet
  Failed", retries "Failed to connect" every few seconds, reconnects when the server is back, game keeps running.
- Windows (CI zip b81f58d = app5, Proton-GE, root ~/sopr-test-win/root): kingdom tour Cap -> Cascade -> Sand -> Wooded
  with the fork mod connected: every kingdom loaded, no FATAL, ~58-60 FPS (faster than the 11-30 FPS measured
  yesterday - warm caches). The Seaside flight then waited for input (scripted A presses ended): test design.
- check_vanilla after W-T: 0 differing files.

- After W-W (0f74aa3): Linux reboot with the mod got past the threads (31 stopped in 27 ms) and then crashed:
  `signal 11` in a host thread, renderer_tick -> adpcm_next (audio.c:130) reading the guest heap after backend_reset
  -> vk_exec_reset unmapped the placed heap (VK_EXT_map_memory_placed, Linux only; Windows imports host memory).
  **Vanilla reboot crashes the same way** (pre-existing). -> W-X d40c2bd: quiesce host threads before backend_reset.
  Vanilla Linux, two reboots in one run: torn down in 72 / 111 ms, title screen back each time.
- Windows CI zip of 0f74aa3 (app6, root rebuilt with llvm-mingw for the new id): reboot with the mod tears down in
  343 ms (19 hooks) and boots, but `[rtld] g_pAutoLoadList can't be at 0x7003f32020` -> the mod doesn't run after a
  reboot (loader.c g_host_data never cleared). -> W-Y.
- Windows CI zip of 575f56e (app7b), fresh root `~/sopr-test-win/root2`, bundled zig under Proton: W-U's clang mode
  compiled every vanilla and mod file except `main_sites.c`: the slim zig (tools/zig_slim.sh) ships 14 headers, no
  stdio.h, which gen.py's code-mod *_sites.c include. **Real Windows too** (earlier tests used llvm-mingw). -> W-Z.

## Commits (local, branch smoo-plus; pushed to fork ci/smoo-plus: 0f74aa3 run 46567890701, 575f56e run 46570993153)
a5f0126 fs reboot closes host handles (W-V) · 03d3f73 modded library id covers the HLE_FUNC list (W-T; GAMELIB_ID
changes, test libraries rebuild) · 0f74aa3 reboot shuts host sockets as unwinding starts (W-W; + mods.c log separator)
· 575f56e Wine: zig clang + zig cc's flags (W-U) · d40c2bd reboot quiesces host threads before backend_reset (W-X).

## Final tests (2026-12-01 07:30-07:55)
- Windows players' build: CI zip of 6f70308 (app8), empty root `~/sopr-test-win/root2`, no ODYSSEY_CC: bundled zig in
  clang mode built vanilla + mod library, 754 files in 537 s.
- Windows, that root: mod boots, connects; ODYSSEY_REBOOT_AT=1500 -> torn down in 400 ms, mod's aliases mapped again,
  reconnects, Cap Kingdom.
- Linux (checkout HEAD): same reboot with the mod -> 155 ms, mod back with HUD (frame_03600).
- Cross-play + restart (scratch cross_reboot.sh): Linux screen "SrWin connected / disconnected / connected", 2P Speedrun.
- Live smoo.it piplup.smoo.it:1028 (name typed via swkbd, sfdnsres): RecompWin + RecompLin see each other (Linux
  screenshot: "RecompWin connected", tag, 2P Speedrun). ~3 min, clean end.
- CI: 0f74aa3 46567890701, 575f56e 46570993153, 6f70308 46590300034 green; 47c6b15 46594384249 (final).
- Docs: SMOO-PLUS-PORT.md "Restart game, the players' build on both systems, live smoo.it (2026-12-01)".

## After the stop hook (08:00-08:40)
- Regional-coin sync (scratch coin_sync.sh): A Linux in Cascade placed on CoinCollect positions from the stage map
  (scratch copy of session 468ca955's stagefind.py), B Windows in Cap: "Sending packet: Regional Coin Collection" x2 ->
  B "Received ... Type: 13" x2, B's screen "CoinLin got ... Cascade Kingdom regional coins".
- W-AB b8c94d0: `make test-win-native` (win_alias / win_bsd_reboot / win_fs / win_wine tests) in the CI windows job;
  CI 46597936125 on real Windows: 27 + 7 + 42 + 1 checks pass (DeleteFile while open 0xe02, after close/reboot 0;
  Recv/Accept woken in 160 ms; wine_get_version absent). zig_slim there: 35 headers incl. stdio.h.

## Next
- Not verified: the whole game with a GPU on real Windows hardware; macOS code mods (off).
- Owner: merge/release decisions (nothing pushed beyond the fork's ci/smoo-plus).

## "Turn this into a proper fork" (owner, 08:30; choices: merge 1.1.0, own updates + new name, main = SMOO line, publish)
- 480d6ac merge upstream 1.1.0 (26 commits, no conflicts; GAMELIB_ID unchanged a2bcc5d4444c7f68; tests + Linux reboot OK).
- W-AC f4c270f: "Super Odyssey PC Recomp SMOO", own data folders, APP_UPDATE_REPO + release.sh = the fork, 1.1.0.1,
  Discord off, package names, README fork section (I fixed Download/Issues links, removed the RecompLauncher badge,
  softened Windows claims), docs/release-notes-1.1.0.1.md.
- Pushed smoo-plus -> fork main (fast-forward 9d7409b..f4c270f); CI 46603398804 green; packages smoke-tested (AppImage
  Linux, zip under Proton: mod, connect, Restart game); release v1.1.0.1 published; updater check sees it current.
- Mod release sr-1.0.0-recomp.1 on mitch030504/SMOO-Plus (zip: CI nso/npdm + repo romfs + LICENSE + README.txt).
- Fork repo: description, Issues enabled; ci/smoo-plus deleted; local smoo-plus tracks fork/main.

## Multiplayer optional + upstream PRs (owner, 10:00; 3 stacked PRs, one switch, "I open them")
- W-AD 2e2630b: `online` = "Online multiplayer (SMOO-Plus)", off by default; off -> MOD_CODE_NEEDS_ONLINE (no 4th
  module, no mod library, vanilla library; romfs still applies as upstream does), menu note + ko/pt-BR/zh-CN.
- PR tree target (prbuild 9413375): smoo-plus + switch, f4c270f reverted, .ai/ & agent snippets & internal docs out,
  docs/smoo-plus.md in, comments repointed; all tests pass.
- W-AE PR 1 (3 commits: fs handles, quiesce, Wine zig) on 9d7409b; W-AF PR 2 (bsd/sfdnsres/unwind hook/online setting);
  W-AG PR 3 (rest, minimal churn vs PR 1/2). CI green each; in-game: upstream 1.1.0 restart = signal 11, PR 1 fine;
  PR 2 vanilla restarts fine; PR 3 off = vanilla library, on = mod + connect + restart.
- Opened #222, #223, #224 on Simon3Sarkis/super-odyssey-pc-recomp (head branches pr/* on the fork).

## Mismatched display settings (owner asked, 12:00)
Scratch scripts mm_test.sh / proxy_run.sh / proxy/smoo_proxy.py (logging SMOO proxy 1033 -> 1031). Results as in
docs/SMOO-PLUS-PORT.md "Mismatched display settings": all fine; the apparent puppet jitter was screenshot stalls + a
reversing walker (proxy: smooth data; straight walk: smooth, 60 and 120 FPS); one unreproducible half-drawn coin
counter; frame generation untestable under Proton (vanilla too).
