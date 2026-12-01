# Activity Log (append-only)

Tags: #question #bugfix #feature #refactor #spec #plan #review #decision #migration #config #test #docs #deploy #setup

---
## 2026-11-30 16:15 — claude #feature #plan #docs #setup
**Task:** Port SMOO-Plus (online multiplayer mod) into the recomp; then assess "latest SMOO-Plus commit" and Nextendo
compatibility; write the handoff (catch-up entry for the session of 2026-11-29/30, times before 16:15 not recorded).
**Outcome:** SMOO-Plus 0.6.0-pre runs as a lifted 4th module on game 1.0.0 (Linux): two recomp clients see each other,
ImGui menu draws, Online/Player name menu, `make codemod` dev build. Commits 625047c..c8082b4, handoff 4851411.
Feasibility done; owner approved docs/NEXTENDO.md (Nextendo client on 1.4.1 + SMOO-Plus SR-1.0.0). .ai/ bootstrapped.
**Files:** see sessions/2026-11-30/161519-claude-smoo-plus-and-nextendo-plan.md
**Next:** docs/NEXTENDO.md B0 trace spike (needs a 1.4.1 test copy) + A1-A2 (SR-1.0.0 manifest); owner registers the Nextendo app.
---

## 2026-11-30 18:03 CET — Claude (Opus 5.5), aisw profile 4 setup
Set up aisw Claude profile 4 (~/.aisw/profiles/claude/4) to share plugins and skills with the other profiles. No project files changed.
---

## 2026-11-30 20:46 CET — claude (Opus 5.5, orchestrating opencode) #feature #test #bugfix #docs
**Task:** continue NEXTENDO phase 2 + SMOO-Plus A6 + one smoo.it live session (owner OK'd).
**Outcome:** 7 local commits (f2953d7..52641f0): B1 DNS, B2 ssl, B3 part 1 (https + signed catalog), B4 id_token,
control.nacp import (update = 1.3.0). Two SR clients see each other; smoo.it live 3 min OK. SR-1.0.0 crashes on a
first boot without a save (mod bug). B0b blocked on scripted input on 1.4.1; owner played it by hand. W-H running.
**Files:** sessions/2026-11-30/204421-claude-nextendo-phase2.md
**Next:** review/merge W-H; wire nextendo_startup + B6 menu; read the owner's B0b trace log.
---
## 2026-11-30 21:35 CET — claude (Claude Opus 5.5) — Nextendo removed; SMOO SR-1.0.0 fixes and tests
Owner dropped Nextendo ("Remove it"): 491d1be reverts B1-B4 + TLS/https/catalog/nacp. SR first-boot crash fixed
(626bec2, gen.py module-relative wrapper + smoo_fixes.c); checkpoint sync verified (1c63196, tools/smoo/sync_test.sh);
six-kingdom tour OK (be74558); 1.4.1 input gap was zsh `:A`. W-L (gamebuild of the mod's library) running via MCP.
**Files:** sessions/2026-11-30/213119-claude-nextendo-removed-smoo-sr.md, decisions/2026-11-30-nextendo-dropped.md
**Next:** review/merge W-L, real player-build test; regional coins; Windows/macOS code mods.
---

## 2026-11-30 23:00-00:00 CET — claude (Claude Opus 5.5, aisw profile 4; resumed session 05161851 of profile 3) #feature #bugfix #test #docs #deploy
**Task:** continue SMOO-Plus Windows work after the usage limit (owner: "continue what this session was doing").
**Outcome:** recovered W-P's zig/Wine root cause (NtLockFile STATUS_NOT_IMPLEMENTED) from its log; Windows game code
built under Proton with llvm-mingw clang (ODYSSEY_CC); vanilla boots but 2-3 FPS (upstream v1.0.8 the same: Wine);
official SR-1.0.0 crashed on Windows (svc 0x74 alias) -> W-Q e4d03f2 refuses it cleanly; W-N (fork build as known mod)
merged 01f9531 and pushed to the fork's ci/smoo-plus; Linux CI job failed on an AppImage-runtime download (rerun).
**Files:** sessions/2026-11-30/230506-claude-smoo-windows-forks.md
**Next:** fork build boot under Proton (aliases, connect); push e4d03f2 + docs to CI; owner: zig under Wine.
---

## 2026-12-01 01:25 CET — claude (Claude Opus 5.5, aisw profile 4) #bugfix #test #docs
**Task:** continue SMOO-Plus on Windows (Proton-GE) after the fork build's first Windows boot.
**Outcome:** fork build aborted in NVN on Windows -> packaged generators had no HLE_FUNC list (all packages; W-R
45d63c1); then DeleteFile abort -> fs never closed guest files (upstream bug; W-S b81f58d). With CI zip of b81f58d:
SMOO-Plus fork plays on Windows, Windows + Linux clients see each other on one server; official SR refused cleanly.
**Files:** sessions/2026-11-30/230506-claude-smoo-windows-forks.md; docs 02ecbe2
**Next:** GAMELIB_SRCS + hle_funcs; owner: zig under Wine; live smoo.it with a Windows client.
---
## 2026-12-01 08:05 CET - claude (Opus 5.5, profile 4) - SMOO-Plus bug-free on Windows + Linux (owner /goal)
Found and fixed (workers W-T..W-AA via the opencode MCP, reviewed + merged): Restart game hang with the mod (blocked
socket), Restart game Linux crash (audio mixer read the unmapped placed heap; vanilla too), mod not back after a
restart (loader host data), fs handles on restart, Windows release can't compile under Proton (zig cache lock ->
zig clang + zig cc's flags, byte-identical), Windows slim zig lacked stdio.h for a mod's *_sites.c (real Windows too),
mod lib id + HLE_FUNC list, override dedupe. Verified: AppImage + Windows zip players' builds on empty roots, restarts
with the mod on both, server drop/reconnect, Windows kingdom tour, cross-play across a restart, live smoo.it with a
Windows + a Linux client.
**Files:** sessions/2026-12-01/032200-claude-smoo-win-linux-bugfree.md; commits a5f0126..47c6b15; docs SMOO-PLUS-PORT.md
**Next:** regional-coin sync (unverified), real Windows hardware, owner's merge/release decision.
---
## 2026-12-01 08:40 CET - claude (Opus 5.5, profile 4) - regional-coin sync + real-Windows CI tests
Regional-coin sync verified Linux -> Windows (Cascade, packets + event log). W-AB b8c94d0: `make test-win-native` runs
the Windows-specific runtime tests natively in CI (real windows-2022): all pass (aliases 27, bsd reboot 7, fs 42, Wine
detection off). CI 46597936125 green.
**Files:** sessions/2026-12-01/032200-claude-smoo-win-linux-bugfree.md; docs SMOO-PLUS-PORT.md
**Next:** whole game on real Windows hardware (owner's machine), owner's merge/release decision.
---
## 2026-12-01 08:45 CET - claude (Opus 5.5, profile 4) - real-Windows full-game run: no machine available
Looked for a real Windows machine to run the whole game with a GPU: the Unraid server has no VMs, this PC has no
virtualization tooling and one GPU (the Linux host's), the CI runner has no GPU and must not get the game files.
Needs the owner's Windows PC: the CI zip of ff1d915/e60ec47 (fork run 46597936125) + the fork mod; checklist in
docs/SMOO-PLUS-PORT.md "Restart game, the players' build on both systems".
---
## 2026-12-01 09:25 CET - claude (Opus 5.5, profile 4) - proper fork: Super Odyssey PC Recomp SMOO 1.1.0.1
Owner: proper fork. Upstream 1.1.0 merged (480d6ac); W-AC f4c270f own name/data folder/updates, 1.1.0.1; fork main =
SMOO line; release v1.1.0.1 (zip + AppImage, smoke-tested) and mod release sr-1.0.0-recomp.1 published; repo
description + Issues; ci/smoo-plus removed.
**Files:** sessions/2026-12-01/032200-claude-smoo-win-linux-bugfree.md; README.md; docs/release-notes-1.1.0.1.md
**Next:** real-Windows play-test (owner); next main push / release needs the owner's OK.
---
## 2026-12-01 11:30 CET - claude (Opus 5.5, profile 4) - multiplayer optional; upstream PRs #222 #223 #224
Owner: make multiplayer optional and PR it upstream (3 stacked PRs, one switch, Claude opens them). 2e2630b single switch
on the fork line (local). PRs built from upstream 1.1.0: #222 vanilla fixes, #223 online groundwork, #224 SMOO-Plus
behind the switch; each CI-green (native Windows tests) and checked in the game.
**Files:** sessions/2026-12-01/032200-claude-smoo-win-linux-bugfree.md; ~/sopr-wk/pr{1,2,3}/
**Next:** upstream review; owner's OK before pushing the switch to the fork's main / a 1.1.0.2 release.
---
## 2026-12-01 12:30 CET - claude (Opus 5.5, profile 4) - multiplayer across mismatched display settings
FPS 60/120, aspect 16:9/21:9/4:3, resolution 50%/2x, handheld/docked, two clients: sync, tags, menus, puppet motion
fine (jitter = screenshot-stall artifact, proven with a logging proxy and straight walks). Frame generation not
testable under Proton (vanilla the same). Docs: SMOO-PLUS-PORT.md.
---
## 2026-12-01 12:45 CET - claude (Opus 5.5, profile 4) - PR #224 updated with the display-settings testing
pr/smoo-plus +8a2a2f3 (docs/smoo-plus.md: tested across mismatched display settings; plain push), #224 body: test
section extended. #222 / #223 unchanged (nothing new for them).
---
---
## 2026-12-01 14:20 CET - claude (Opus 5.5, profile 4) - macOS: SMOO-Plus support in progress; PR #224 breaks macOS start
Owner wants macOS working. W-AI: Mach VM aliases etc. (756a1f9, ci/pr3-macos). CI probe: Apple Silicon reserves
0xFC0000000-0x7000000000, so #224's rtld slot at 0x6FFF000000 stops the macOS app from starting at all. W-AJ moving the
macOS rtld slot below it. Session: sessions/2026-12-01/141933-claude-smoo-macos.md.
---
## 2026-12-01 15:06 CET - claude (Opus 5.5, profile 4) - SMOO-Plus on macOS done (CI-tested); #224 updated
Mach VM aliases + macOS rtld slot below 0xFC0000000 (the PR's 0x6FFF000000 kept the macOS app from starting at all).
macOS CI: compile, test-mac-native 43/0, DMG; Linux/Windows CI green. #224 head 785576a (squashed, body updated).
Fork line local: 8041dc0 73b33ca 6c506ad(upstream main merge) faae3cd; CI on ci/smoo-plus-macos (6c506ad) green on macOS (43/0, DMG) + Linux + Windows (runs 46661159940, 46661163092); fork main not pushed.
---
## 2026-12-01 16:32 CET - claude (Opus 5.5, profile 4) - Linux CI: downloads and Ubuntu packages survive outages
tools/fetch.sh retries + sha/.part for every build download; container: retried apt, real failure, mirror list
(azure/archive/kernel.org), CI caches for downloads and the container. Real container build with Ubuntu's archive
blocked: OK. Fork line local 6ebd4c0 7c06633 c4c6572; CI 46680244876 pending.
---
## 2026-12-01 16:49 CET - claude (Opus 5.5, profile 4) - Linux CI fix verified
CI 46680244876 green with the mirror list (caches saved); 46682278226 restored both caches, no downloads, 6.5 min.
---
## 2026-12-01 17:47 CET - claude (Opus 5.5, profile 4) - Released 1.1.0.2; upstream PR #225
Fork main 36f2e2a, release v1.1.0.2 (zip, AppImage, DMG; smoke-tested zip under Proton and AppImage on/off; updater OK).
Upstream PR #225: build download/container fixes on upstream main, CI green on all three OSes.
---
## 2026-12-01 18:33 CET - claude (Opus 5.5, profile 4) - Handoff commit pushed to fork main (owner: "go ahead")
.ai/ notes only (release 1.1.0.2, PR #225); no code, no release.
