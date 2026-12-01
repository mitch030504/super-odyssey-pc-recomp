# Agent Handoff
Last updated: 2026-12-01 01:25 CET by claude (Claude Opus 5.5, Claude Code, aisw profile 4, orchestrating opencode via the MCP)

## Active Work
- **SMOO-Plus SR-1.0.0 on Linux and Windows** (branch `smoo-plus`; local commits, also pushed to the owner's fork
  `mitch030504/super-odyssey-pc-recomp` branch `ci/smoo-plus` for CI builds - standing permission, never origin/main).
  - Last session: [sessions/2026-11-30/230506-claude-smoo-windows-forks.md](sessions/2026-11-30/230506-claude-smoo-windows-forks.md)
    (session 05161851 in aisw profile 3 hit the usage limit at 22:32 CET; resumed in profile 4 at 23:00).
  - Windows under Proton-GE: vanilla and the SR mod's library build there with `ODYSSEY_CC=<llvm-mingw UCRT clang>`
    (bundled zig can't run under Wine: NtLockFile); the app boots but runs at 2-3 FPS (upstream v1.0.8 the same: Wine,
    not this branch). Official SMOO-Plus builds crashed on Windows (svc 0x74 alias) -> refused cleanly since e4d03f2.
  - **SMOO-Plus works on Windows (under Proton) and cross-plays with Linux**: the fork build "SMOO-Plus SR-1.0.0
    (recomp fork)" (fe0c76d5, 01f9531) needed 45d63c1 (packaged generators lacked the HLE_FUNC list) and b81f58d (fs never
    closed guest files' host fds). Verified with CI zip of b81f58d: NVN, connect, Cap Kingdom, settings.byml rewrite,
    Windows + Linux clients see each other (screenshot: "SrWin connected", "2P Speedrun"). Official SR-1.0.0 on
    Windows: refused cleanly (e4d03f2). Test roots: `~/sopr-test-win/root` (Windows, fork mod; official one in
    `~/sopr-test-win/mods-aside`), `~/sopr-test-srf` (Linux fork; app `~/sopr-test-141/build-ws`).
  - Nothing running at handoff (no workers, no background jobs).
  - The checkout has an untracked `extracted -> ~/sopr-test-100/extracted` symlink (needed by `make codemod`/gen);
    it is NOT git-ignored: never `git add -A` in the checkout while it is there (or delete it).

## Recent Completions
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
- Owner: should the shipped Windows build work under Wine/Proton (compile with `zig clang` + zig cc's flags instead of
  `zig cc`, or fall back to that when zig's cache lock fails)? Real Windows is unaffected.
- macOS code mods: still off.
- Follow-up (small): `tools/hle_funcs.py` is not in the Makefile's GAMELIB_SRCS, and the mod library id doesn't
  include the HLE_FUNC list - a runtime change that adds an HLE_FUNC wouldn't rebuild players' mod libraries. Cross-play with Ryujinx / Switch is the owner's test.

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
