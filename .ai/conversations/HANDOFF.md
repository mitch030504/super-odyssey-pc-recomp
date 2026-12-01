# Agent Handoff
Last updated: 2026-12-01 17:47 CET by claude (Claude Opus 5.5, Claude Code, aisw profile 4, orchestrating opencode via the MCP)

## Active Work
- **Released: Super Odyssey PC Recomp SMOO 1.1.0.2 (owner "go ahead", 2026-12-01).** Fork `main` = 36f2e2a (fast-forward
  from 43a1f17): the multiplayer switch, macOS SMOO-Plus + rtld slot, upstream main merge, the CI download/container
  fixes, README (1.1.0.2, the switch, macOS). https://github.com/mitch030504/super-odyssey-pc-recomp/releases/tag/v1.1.0.2
  with Windows zip, AppImage and macOS DMG, all from CI on ci/release-1.1.0.2 (runs 46689731168, 46689728642; branch
  deleted). Notes: ~/sopr-wk/release-1.1.0.2.md (upgrade: the 1.1.0.1 "Online" setting is the same key - on stays on).
  Tested before publishing: Windows zip under Proton (root2: connect 127.0.0.1:1031, Cap Kingdom, Restart game,
  reconnect, screenshot OK); AppImage with a 1.1.0.1-style settings.ini online=1 (mod, connect, restart, reconnect,
  screenshots OK) and online=0 (vanilla library, NEEDS_ONLINE message, no connection, title screen). Updater: 1.1.0.1 sees
  v1.1.0.2, 1.1.0.2 sees itself current. DMG: built + test-mac-native on CI only, not run on a Mac.
- **Upstream PR #225 (owner "go ahead")**: pr/ci-downloads (5e36b16, 3 commits on upstream main cba384d, no fork run
  numbers), independent of #222-#224; fork CI green on Linux/Windows (46689555719) and macOS (46694319157). Body:
  ~/sopr-wk/prci/body.md. Upstream PRs open: #222 #223 #224 #225.
- **Linux CI robustness (owner, 2026-12-01 "why not fix the linux issue?") - DONE, in fork main 1.1.0.2 and upstream PR #225.**
  - Session: [sessions/2026-12-01/163200-claude-linux-ci-downloads.md](sessions/2026-12-01/163200-claude-linux-ci-downloads.md).
  - Two external outages broke the Linux job: GitHub's asset host (HTTP 618, type2-runtime) and archive/security.ubuntu.com
    unreachable from GitHub's runners (>10 min, while azure.archive.ubuntu.com and kernel.org answered).
  - Fork line (local smoo-plus, not pushed): 6ebd4c0 tools/fetch.sh (all build downloads: curl retries ~10 min, .part +
    sha256, broken files deleted; CI caches build/linux/src and the macOS DMG job's source archives), 7c06633
    (appimage.sh stops on a failed container build; Containerfile update+install retried ~10 min, apt update fails on
    unfetched lists; container tagged by Containerfile hash and cached in CI via podman save/load), c4c6572 (amd64 apt
    sources via mirror+file: azure, archive, kernel.org). Work clone ~/sopr-wk/wak-fetch (1470d21 d31ecfc b4f5c87), CI
    branch ci/fetch-retry.
  - Verified: local fake-server tests (fetch 21/21, appimage stub 9/9, apt retry stub 19/19); the real container built
    with docker here with archive/security.ubuntu.com blocked (clang 21.1.8, Python 3.12.16); CI 46667035373 Windows +
    46667030301 macOS green with the new fetch; CI 46671749074 Linux failed only because of the Ubuntu outage (the retry
    worked as designed). CI 46680244876 (mirror list): Linux + Windows green, both caches saved; CI 46682278226: both caches restored,
    container loaded, no apt / downloads, Linux job 6.5 min (was 9.5).
  - Not in the upstream PRs (could be a small separate upstream PR - ask the owner).
- **macOS (owner, 2026-12-01: "i need it to work with macos") - DONE in code + CI; not played on a Mac.**
  - Session: [sessions/2026-12-01/141933-claude-smoo-macos.md](sessions/2026-12-01/141933-claude-smoo-macos.md).
  - Found and fixed: with #224's rtld slot at 0x6FFF000000 the **macOS app could not start at all** (switch on or off):
    every Apple Silicon process keeps 0xFC0000000-0x7000000000 reserved (CI probe on macOS 15.8 / 26.7, branch
    `ci/macos-probe`, diagnostic only). macOS now: window = upstream's GUEST_LO..GUEST_HI, rtld slot a separate 16 MB
    reservation scanned down from 0xF00000000 (got 0xeff000000 on CI; none free -> mod off that boot, never fatal);
    RTLD_BASE = rt_rtld_base() on macOS only. Linux/Windows unchanged (0x6FFF000000).
  - SMOO-Plus on macOS: Mach VM aliases (platform/macos.c, mach_vm_remap copy=FALSE), OS rule Windows+macOS = fork build
    (alias64k) only, Metal tex_handle_live, DMG ships data/mods/smoo-plus, tests/mac_alias_test.c (`make
    test-mac-native`, 43 checks) in macos-build.yml's compile-check.
  - **PR #224 updated** (force-with-lease, no reviews yet): head 785576a = one squashed commit "Code mods on macOS"
    replacing bca4214; body updated (~/sopr-wk/pr3/body.md). CI on that tree (ci/pr3-macos a288a87): macOS compile +
    test-mac-native 43/0 + DMG (run 46659647423), Linux + Windows native tests (run 46659650503).
  - **Fork line (local smoo-plus, NOT pushed to fork main):** 8041dc0 + 73b33ca (the two macOS commits), 6c506ad merge of
    upstream main (a0e3156: macOS accepts Mach-O game libraries - upstream's fix, so ours was dropped), faae3cd docs.
    Linux in-game smoke OK (mod on, rtld 0x6fff000000, 11 aliases, no crash). CI on ci/smoo-plus-macos (runs
    46661159940 macOS, 46661163092 Linux/Windows): all green, 43/0 on macOS. Pushed in 1.1.0.2 (owner's OK).
  - Not verified: anything on a real Mac (the mod's menus through Metal, a connection, the players' build of the mod's
    library on macOS). The owner's Mac, if any, is the next step.
  - Linux CI's AppImage step sometimes fails on GitHub's asset host (HTTP 618 for type2-runtime) - external; rerun.
- **Upstream PRs open (owner asked, 2026-12-01; opened from mitch030504 with gh):** #222 vanilla fixes
  (`pr/vanilla-fixes`: fs handles, Restart-game quiesce, zig under Wine; 3 commits on upstream 1.1.0 9d7409b), #223 online
  groundwork (`pr/online-services`: bsd, sfdnsres, rt_unwind_hook, `online` setting off, no menu), #224 SMOO-Plus behind
  one switch "Online multiplayer (SMOO-Plus)" off by default (`pr/smoo-plus`; GAMELIB_ID 628baa16 -> 060a3007). Stacked:
  #223 on #222, #224 on #223. Each: fork CI green incl. native Windows tests (runs 46615129998 / 46617607945 /
  46621065483), in-game checked on Linux (#222: upstream 1.1.0 crashes on Restart game, the PR doesn't; #224: switch
  off = vanilla library, on = mod + connect + restart). Build clones: ~/sopr-wk/prbuild (pr1, pr3-target 9413375),
  waf-pr2, wag-pr3; bodies/messages in ~/sopr-wk/pr{1,2,3}/. Not in the PRs: fork identity, .ai/, internal docs
  (docs/smoo-plus.md instead of SMOO-PLUS-PORT.md). Follow review comments there; updates: amend the PR branch, CI via
  ci/pr* branches.
- **The switch on the fork line:** 2e2630b (local `smoo-plus`, not pushed to fork main): same single switch, off by
  default. Pushing it / a 1.1.0.2 release needs the owner's OK (fork users would have to turn it on).
- **The fork is its own app now (owner, 2026-12-01): "Super Odyssey PC Recomp SMOO" 1.1.0.1** - upstream 1.1.0 merged
  (480d6ac, no conflicts) + the SMOO-Plus line; own name, data folder (Linux `~/.local/share/super-odyssey-pc-recomp-smoo`,
  macOS `io.github.mitch030504.superodysseyrecompsmoo`, Windows its own folder), updates from
  `mitch030504/super-odyssey-pc-recomp` (f4c270f). **The fork's `main` = this line** (local `smoo-plus` tracks
  `fork/main`; `ci/smoo-plus` deleted). Released: https://github.com/mitch030504/super-odyssey-pc-recomp/releases/tag/v1.1.0.1
  (Windows zip + AppImage from CI run 46603398804, both smoke-tested: mod, connect, Restart game; the updater sees
  v1.1.0.1 as current) and the mod https://github.com/mitch030504/SMOO-Plus/releases/tag/sr-1.0.0-recomp.1 (CI build
  of 380f69d + romfs, MIT). Fork repo: description set, Issues on. Discord presence off (no app id of the fork's).
  Next main push / release: ask the owner. Upstream updates: merge origin/main by hand, bump the 4th number.
- **SMOO-Plus SR-1.0.0 on Linux and Windows** (the line above).
  - Last session: [sessions/2026-12-01/032200-claude-smoo-win-linux-bugfree.md](sessions/2026-12-01/032200-claude-smoo-win-linux-bugfree.md)
    (owner /goal: "keep going until fully functional without bugs on windows and linux").
  - **State: no known bug on Linux or Windows (Proton) for the fork build.** Verified this session: players' builds from
    CI packages on empty data roots (Linux AppImage; Windows zip with the bundled zig under Proton), the mod connects,
    "Restart game" with the mod on both (was: hang, Linux crash - vanilla too -, mod not back), server drop/reconnect,
    Windows kingdom tour, Windows + Linux cross-play across a Windows restart, live smoo.it (piplup.smoo.it:1028) with a
    Windows and a Linux client. Details: docs/SMOO-PLUS-PORT.md "Restart game, the players' build on both systems".
  - Also verified: regional-coin sync Linux -> Windows (Cascade); the Windows-specific runtime parts natively on real
    Windows in CI (`make test-win-native`, CI run 46597936125). Not verified: the whole game with a GPU on real Windows
    hardware (Proton only), macOS code mods (off).
  - Test roots: Linux `~/sopr-test-srf` (app `~/sopr-test-141/build-ws`, libraries for GAMELIB_ID a2bcc5d4444c7f68),
    `~/sopr-test-lin/root` (AppImage of b81f58d; old id now); Windows `~/sopr-test-win/root2` (player-built by the CI
    zip of 6f70308 = `~/sopr-test-win/app8`), `~/sopr-test-win/root` (llvm-mingw-built, CI zip of 0f74aa3 = app6).
    Local Sanae servers 127.0.0.1:1031 / 1027 (old sessions' scratchpads; gone after a reboot).
  - Nothing running at handoff (no workers, no background jobs).
  - The checkout has an untracked `extracted -> ~/sopr-test-100/extracted` symlink (needed by `make codemod`/gen);
    it is NOT git-ignored: never `git add -A` in the checkout while it is there (or delete it).

## Recent Completions
- [2026-12-01 claude/opencode W-AD..W-AG] upstream PRs #222 #223 #224 opened; single switch 2e2630b on the fork line #deploy
- [2026-12-01 claude/opencode W-AC] f4c270f fork identity (SMOO 1.1.0.1), upstream 1.1.0 merged; releases v1.1.0.1 + sr-1.0.0-recomp.1 #deploy
- [2026-12-01 claude/opencode W-AB] b8c94d0 make test-win-native runs on real Windows in CI (aliases, bsd reboot, fs delete, Wine detection); regional-coin sync verified #test
- [2026-12-01 claude] Windows + Linux cross-play across a restart; live smoo.it with Windows + Linux clients; docs #test
- [2026-12-01 claude/opencode W-Z] 6f70308 slim zig ships every header gen.py can emit (mod library: stdio.h) #bugfix
- [2026-12-01 claude/opencode W-Y/W-AA] e700a03 mod runs again after Restart game (host data reset); 47c6b15 overrides #bugfix
- [2026-12-01 claude/opencode W-X] d40c2bd Restart game: host threads quiesced before the heap goes (Linux crash, vanilla too) #bugfix
- [2026-12-01 claude/opencode W-U] 575f56e Windows release compiles under Wine/Proton (zig clang + zig cc's flags) #bugfix
- [2026-12-01 claude/opencode W-W] 0f74aa3 Restart game no longer hangs on a blocked socket call (rt_unwind_hook) #bugfix
- [2026-12-01 claude/opencode W-T/W-V] 03d3f73 mod lib id covers the HLE_FUNC list; a5f0126 fs handles closed on reboot #bugfix
- [2026-12-01 claude/opencode W-S] b81f58d fs closes IFile/IDirectory host handles (Windows DeleteFile abort) #bugfix
- [2026-12-01 claude] SMOO-Plus fork build runs on Windows under Proton; Windows + Linux cross-play; official refused #test
- [2026-12-01 claude/opencode W-R] 45d63c1 packages ship gamelib-src/hle_funcs.txt; gen.py --hle-funcs, fails loudly #bugfix
- [2026-11-30 claude/opencode W-Q] e4d03f2 Windows refuses official SMOO-Plus builds (MOD_CODE_NEEDS_OS) instead of crashing #bugfix
- [2026-11-30 claude/opencode W-N] 01f9531 our fork's SR-1.0.0 build is a known code mod (manifest, table, sha-keyed wrapper) #feature
- [2026-11-30 claude] Proton-GE: Windows game-code build via llvm-mingw, boot tests, zig/Wine root cause, speed baseline #test
- [2026-11-30 claude] ad86b14/eae4a78 docs + packages ship data/mods/smoo-plus/*.json #docs
- [2026-11-30 claude/opencode W-M] f9fa948 Windows code mods: placeholders, section views, RW aliases #feature
- [2026-11-30 claude/opencode W-L] cf30f3f players' gamebuild makes the code mod's library #feature
- [2026-11-30 claude] e447376 sfdnsres hostent byte order (smoo.it by name); ab169e2 Windows ws2_32 #bugfix
- [2026-11-30 claude] forks: mitch030504/SMOO-Plus sr-1.0.0-recomp, LibHakkun recomp-win-alias, recomp ci/smoo-plus #deploy
- [2026-11-30 claude] be74558 SR kingdom tour (6 kingdoms, connected, no crash); 1.4.1 input gap = zsh `:A` #test
- [2026-11-30 claude] 1c63196 checkpoint sync verified (`tools/smoo/sync_test.sh`, `tools/smoo/modlog.py`) #test
- [2026-11-30 claude] 626bec2 SR first boot without a save fixed (gen.py rel wrapper + runtime/hle/smoo_fixes.c) #bugfix
- [2026-11-30 claude] 491d1be Nextendo client removed (owner) #refactor
- [2026-11-30 claude/opencode W-J] 52641f0 import keeps `control.nacp` (+ `--extract-control-nacp`); update = 1.3.0 #feature
- [2026-11-30 claude/opencode W-G] 0e9405f HTTPS layer (curl config on stdin / WinHTTP) + Ed25519-signed catalog #feature
- [2026-11-30 claude/opencode W-I] fdd4bd5 `acc` RS256 id_token with nnex, per-install key, provider hook #feature
- [2026-11-30 claude] 17790f1 SR-1.0.0 crashes on a first boot without a save (mod bug); test notes #docs
- [2026-11-30 claude/opencode W-F] 7e09751 real `ssl` service on tls.c over the guest socket #feature
- [2026-11-30 claude/opencode W-E] 9be747f DNS redirection + `nextendo` setting #feature
- [2026-11-30 claude] A6: two SR-1.0.0 clients see each other on the local server; one smoo.it live session OK #test
- [2026-11-30 claude] f2953d7 docs left over from the second session #docs
- [2026-11-30 claude] 39cf764 gen.py: SR-1.0.0 `bl backup` calls via rt_dispatch (+ Makefile subsdk0) #bugfix
- [2026-11-30 claude/opencode W-D] 3e0602d smoo.it server picker #feature
- [2026-11-30 claude/opencode W-C] 1e96f3e TLS client layer on vendored Mbed TLS 3.6.8 + pinned roots #feature
- [2026-11-30 claude] 69ba54d / 99470b1 / 5a9177e SR-1.0.0 known mod, manifest, IPC/ssl trace #feature
- [2026-11-30 claude] SMOO-Plus 0.6.0-pre port, two clients, menu, make codemod (625047c..c8082b4) #feature

## Pending Decisions
- smoo.it live tests: allowed (owner, 2026-11-30 21:41).
- macOS code mods: implemented and CI-tested (2026-12-01); a play-test needs a Mac (owner).
- Cross-play with Ryujinx / Switch is the owner's test.

## Key Context
- Read `docs/AI-HANDOFF.md` first (rules: no push/publish, never the owner's install/saves). **Owner has no Steam Deck.**
- **GitHub (owner's standing permission):** push only to the fork's `ci/**` branches
  (`git -c credential.helper= -c credential.helper='!gh auth git-credential' push -q fork smoo-plus:refs/heads/ci/smoo-plus`);
  download CI zips with `TMPDIR=~/sopr-test-win/tmpdl gh run download <id> -R mitch030504/super-odyssey-pc-recomp -n windows-zip`
  (`/tmp` is a shared 24 GB tmpfs and fills up).
- **Claude orchestrates opencode through the opencode MCP** (owner, 2026-11-30: not `opencode run` in Bash):
  `mcp__opencode__delegate_task` with `cwd` = the clone, model `opencode-go/deepseek-v4.1-flash#max`, then a Monitor
  on the run's `events` command / `wait_any`, `get_run`. Briefs in `~/sopr-wk/briefs/`, one remote-less clone per worker (`git clone <checkout>` then
  `git remote remove origin`); Claude reviews every hunk, `git add -A; git diff --cached --binary <base>` →
  `git apply -3 --index` in the checkout, keeps the Makefile CRLF, re-runs tests, commits locally. Never merge the
  workers' `.ai/`. Review catches so far: weak test fakes in ssl.c, Control NCA title match.
- **Any app run needs `ODYSSEY_DATA_ROOT`** (dev switches too): without it the app writes the default data folder
  `~/.local/share/super-odyssey-pc-recomp/` (created by mistake once this session; removed). The owner's real install
  is `~/.local/share/power-moon-recomp` - never touch it.
- Test copies: `~/sopr-test-141` (game update really 1.3.0; app `B=~/sopr-test-141/build DEPS=~/sopr-test-141/deps
  SHADERC=-lshaderc_shared`; 100% save master `save-complete/`, run copies in `runs/<name>/save` via `ODYSSEY_SAVE_DIR`;
  `~/sopr-test-sr-a`/`-b` (SR-1.0.0 on 1.0.0, each with a save and a warm shader
  cache; run from the checkout with `ODYSSEY_GAME_LIB=$PWD/build/sr/odyssey_game.so`; the app works in the data root,
  so screenshots land in `<root>/build/frames`), `~/sopr-test-100`/`-100b` (0.6.0-pre).
- Scripted input: build `ODYSSEY_INPUT` outside zsh or with braces (`$f:A` is zsh's absolute-path modifier: the
  earlier "doesn't reach the 1.4.1 notifications" gap was that). Mario can be placed with
  `ODYSSEY_TEST_PLACE=<frame>:<x>:<y>:<z>[;...]`; stage-map positions via the scratch reader `stagefind.py` (copy in
  this session's scratchpad `tools/`, from session 468ca955's). `~/sopr-test-sr-fresh` = a save-less SR data root.
- SR build: `make -j28 GEN=generated-sr B=build/sr DEPS=$HOME/sopr-test-141/deps SHADERC=-lshaderc_shared
  build/sr/SuperOdysseyRecomp`, then `codemod-libs CODEMOD=$PWD/.refs/smoo-sr/x-Emulator/SMOO-Plus-Speedrun-Emulator/
  SMOO-Plus-Speedrun/exefs/subsdk4 SITES=data/mods/smoo-plus/SR-1.0.0.json` (same GEN/B); only subsdk4 changed this
  session (`tools/venv/bin/python tools/gen.py subsdk4 <subsdk4> 0x7003800000 generated-sr/subsdk4 --simd c --br-all`).
- Local servers: Sanae6 SmoOnlineServer on 127.0.0.1:1031 (scratchpad of session 6d35ab01; gone after a reboot),
  0.5-pre on 1027. `/tmp` is a shared 24 GB tmpfs.
