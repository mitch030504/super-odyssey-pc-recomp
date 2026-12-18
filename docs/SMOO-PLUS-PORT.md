# SMOO-Plus in the recomp (design, 2026-11-29)

**2026-12-01:** this line ships as its own app from the fork mitch030504/super-odyssey-pc-recomp: **Super Odyssey PC
Recomp SMOO 1.1.0.1** (upstream 1.1.0 merged; own name, data folder and updates). Releases: the app
[v1.1.0.1](https://github.com/mitch030504/super-odyssey-pc-recomp/releases/tag/v1.1.0.1), the mod
[sr-1.0.0-recomp.1](https://github.com/mitch030504/SMOO-Plus/releases/tag/sr-1.0.0-recomp.1).

Goal (owner): online multiplayer with SMOO-Plus, **PC recomp players together with Ryujinx and Switch players** on
the same servers. Owner's decisions:

- Use upstream SMOO-Plus/SMOO-Plus, not the Kgamer77 fork.
- Run the **official release `subsdk4`**, recompiled like the game's own modules (no rewrite).
- **0.6.0-pre** first: the full features, protocol family 1, server KleinTimmi/Smoo-Plus-Server 0.5-pre. SR-1.0.0
  later.
- **Game 1.0.0** first; 1.4.1 is a later project.

## Why lift the binary

- The mod's classes subclass the game's (`PuppetActor : al::LiveActor`, layouts, camera posers), and the game calls
  them through guest vtables. So the mod has to be lifted guest code, like `main` and `sdk`.
- Running the very binary console and emulator players install keeps the protocol and behaviour identical. That
  matters because the two release families can't talk to each other: 0.6.0-pre (24-byte header) and SR-1.0.0
  (20-byte header).

## The mod (0.6.0-pre, `subsdk4`, 663,484 B, sha256 prefix `03065ed42408b9f6`)

- A LibHakkun module (sys @ d1822702), game 1.0.0 only. The NSO build id is all zeros, so it is identified by file
  hash. `DT_INIT` is at 0x24af0, `init_array` holds 6 entries, and bss is 6.4 MB.
- Stripped: mod functions have no names. Game symbols resolve at boot from the embedded "sail" DB (Murmur3 hashes,
  1.0.0 offsets).
- Hooks: about 54 entry trampolines, 6 replaces, about 50 mid-function .text writes (B/BL into the mod, NOP,
  MOV/FMOV/CMP immediate, RET; some switched on and off by the twists) and `writeRo` data patches.
- What LibHakkun needs from the OS:
  - `nn::ro::detail::g_pAutoLoadList` (rtld's module list; main is index 1);
  - `svcQueryMemory`;
  - `svcMapProcessMemory` (0x74) for an RW alias of .text;
  - trampolines: the relocated first instructions, then a branch back.
- Network: `nn::socket` TCP (family 1 also has UDP packet types), `nn::nifm`, `GetHostByName`, port 1027. The server
  IP is stored in the common save (`SMOOData`) and typed in through `nn::swkbd`.
- ImGui and the DebugRenderer draw through NVN with precompiled NVN shaders and hook `nvnBootstrapLoader`.
- romfs: additive layouts, objects and `OnlineData/*.txt`. It goes through the existing romfs mod layering.

## Design

1. **Networking HLE**
   - `runtime/services/bsd.c` (`bsd:u`, `bsd:s`) on host sockets, with FreeBSD sockaddr, errno and flag mapping.
   - `runtime/services/sfdnsres.c`.
   - `runtime/hle/nifm.c` reports online only with the setting `online`, which is **off** by default (G5), plus
     `ODYSSEY_ONLINE`.
2. **A fourth guest module**
   - The loader takes `subsdk4` from an enabled code mod (Emulator or Switch zip layout) at its own base.
   - It is lifted with the others and initialised in rtld's order.
   - The Mods tab recognises known code mods by hash and needs game 1.0.0 for them.
3. **LibHakkun's OS edges**
   - A guest `g_pAutoLoadList`.
   - svc 0x74/0x75 as a real write-through alias of the module image, backed by a shared mapping only when a code
     mod is on.
   - A trampoline resolver in `dispatch_slow`: the backup at a missed address branches back to `T+4k`, so it runs
     `f_T_original`.
4. **Live sites**
   - A manifest per mod build, `data/mods/smoo-plus/<hash>.sites`: guest address, original word, entry or mid.
     `tools/mod_sites.py` makes it from the release source's `syms/**/*.sym` and offsets, and a record run checks it.
   - The generator compiles each site as a check of the live instruction word.
     - Entry sites keep their lifted body as `f_X_original` (external, `-fvisibility=hidden`: the module's own, which its
       `<module>_sites.c` registers) and check the word around it - and around an `ORIGINAL_WRAPPERS` wrapper, so direct
       callers are covered too. The check is the load, the compare and the branch: nothing else runs per call.
     - Mid sites run `codemod_exec`: NOP, B/BL imm26, RET, MOV/FMOV/CMP immediate; anything else is a loud `FATAL`.
     - The runtime's declarations sit at the top of each chunk file that has a site, not inside a function.
   - An empty manifest means the generated code is byte-identical to today.
   - Every alias write outside the manifest is logged and shown, never silent.
5. **Bring-up, on test copies only**
   - The mod boots with online off.
   - ImGui works.
   - Two recomp clients on a local 0.5-pre server.
   - Twists and gamemodes.
   - swkbd and save persistence.
   - Cross-play with Ryujinx or Switch, after checking that two Ryujinx clients work with that server.

## Acceptance

- No mod: generated code unchanged, no new `[hitch]` frames, every default unchanged.
- With the mod: 0 alias writes outside the manifest, puppets synced with a Ryujinx client on the same server.
- Bench numbers in Bonneton with the mod off and on.
- Windows still builds.

## Status (2026-11-30, branch `smoo-plus`, local only)

**Works, on Linux with game 1.0.0 and the official 0.6.0-pre `subsdk4` (Emulator zip):**
- The mod boots: all five modules in rtld's list, the sail symbols resolve, 37 hooks and 12 patches install, and the
  trampolines resolve to the lifted originals. Its layouts render ("Connecting to Server").
- It connects to KleinTimmi/Smoo-Plus-Server 0.5-pre (built from source, run locally on 127.0.0.1:1027).
- **Two recomp clients see each other**: each shows the other's Mario puppet with its name tag in Cap Kingdom, both
  ways (screenshots at frame 8000 on both clients). They stay connected for a 4-minute run, and the server relays
  their game and costume packets.
- Vanilla is unchanged: the generated code is byte-identical (`.refs/check_vanilla.sh`), and every new runtime path
  sits behind "a code mod is on" or the `online` setting.
- Held frames with the mod, two clients in Cap Kingdom, per 10 s: mostly 0-5, one window of 29.
- The mod's ImGui debug menu (ZR + Up) draws: FPS, server, socket state, mod and server version.
- The server address typed in once is kept in the mod's save: the next start connects without asking.

**Things that weren't obvious (the fixes are in the commits):**
- The mod's clang code has compressed jump tables. `gen.py --br-all` lifts every `br` target and doesn't split
  functions at a table base.
- rtld's symbol lookup order matters. A global symbol is the first loaded module's (main before sdk). The sdk's sized
  `operator delete` reaches `operator delete` through its PLT, which is main's (the game's heap). With the sdk's own,
  the mod's deletes hit the SDK heap (`nnmem_nlib_debug_break`). `loader.c` does rtld's lookup when a code mod is on.
- The mod finds `nvnBootstrapLoader`, nifm and swkbd through sail, so it reaches the real SDK code. In `--sites`
  mode those 11 SDK functions get the HLE bodies. Replacing all 71 HLE'd SDK functions hangs SDK init.
- The mod's romfs adds new directories. `fs.c` creates them in a relocated directory table.
- Servers tell players apart by the account id. Online, each install has its own random id, kept in the data root's
  `online-account.bin`. Offline, the fixed id is used as before.
- NVN's texture handle 0 is a real texture (texture 0, sampler 0). The mod's ImGui font sits there in its own pools;
  the executor read 0 as "nothing bound", so every glyph was transparent. The game itself never registers below the 256
  reserved descriptors, so its draws keep the old path.
- `GAMELIB_ID` is only defined (by the Makefile) for `gamelib.c` and `gamebuild.c`. `codemod.c` compared the modded
  library's id with the header's `"dev"` fallback, so no modded library ever matched; it uses `gamelib_id()` now.

**Running a test client (dev build):**
- One command builds the vanilla game code and the mod's, and the modded library next to the vanilla one:
  `make codemod CODEMOD=<the release's exefs/subsdk4> SITES=data/mods/smoo-plus/0.6.0-pre.json` (what it does per step:
  `make gen CODEMOD=… SITES=…`, then `make codemod-libs CODEMOD=… SITES=…`; README.md, *Code mods*). The library is
  `build/odyssey_game-<first 8 hex of the mod's sha256>.so`, holding main, subsdk0, subsdk4 and sdk.
- The library is found next to the vanilla one; the manifest (`data/mods/...`) next to the app or in the checkout.
- Online and the player name: the Mods tab's *Online* section, or `ODYSSEY_ONLINE=1` and `ODYSSEY_PLAYER_NAME=<name>`
  for one run (default Link). `ODYSSEY_SWKBD_TEXT="<server ip>;<port>"` answers the mod's two keyboards in order (tests).
  A second client needs its own `ODYSSEY_DATA_ROOT`.

**Not done yet:**
- Cross-play with Ryujinx or Switch on the same server (the owner's step). First check that two Ryujinx clients work
  with 0.5-pre.
- The player-facing build: `runtime/gamebuild.c` doesn't lift `subsdk4` or pass `--sites` / `--br-all` yet (see
  `.refs/parked/w2b-gamebuild-setup.diff`). The Makefile's dev path is done: `make codemod CODEMOD=… SITES=…` builds
  the modded library (one library, all four modules, its own id).
- (Since done: Windows maps the aliases with placeholders and section views, macOS with Mach VM remaps; on both only
  the recomp fork's SMOO-Plus build runs, whose aliases are 64 KB-congruent. macOS keeps 0xFC0000000-0x7000000000
  reserved in every process, so there the rtld slot is a separate 16 MB reservation below 0xF00000000 and the
  window is upstream's; Linux and Windows keep rtld at 0x6FFF000000.)
- Untested: twists and gamemodes in play (in 0.6.0-pre neither patches game code at run time: every site is written
  at boot), the mod's settings window.
- Later: game 1.4.1.

**Switched to SR-1.0.0 (owner, 2026-11-30)**, the newest official release (speedrun-only: shared moons, checkpoints
and regional coins, scenario sync, no gamemodes, twists or capture sync), keeping 0.6.0-pre recognised. The default
branch's newest commit was ruled out: no official build, a changed cap packet layout (can't play with 0.6.0-pre players)
and no matching server release. Progress and test setup: "SR-1.0.0" below.

## SR-1.0.0 (2026-11-30)

**Done (local commits on `smoo-plus`)**
- 99470b1 manifest `data/mods/smoo-plus/SR-1.0.0.json` (`tools/mod_sites.py --release SR-1.0.0`): 39 sites, nothing
  unresolved.
- 69ba54d SR-1.0.0 is a known code mod (sha256 552e8cb3..., the same `subsdk4` in both release zips).
- 3e0602d smoo.it server picker: Mods > Online > Server (live list from api.smoo.it); the mod's server keyboards come
  filled in with the pick.
- 39cf764 `tools/gen.py`: in a code mod's module, a direct `b`/`bl` to a zero word of the image (SR-1.0.0 calls its
  static trampoline backups with `bl backup`, 392 times) goes through `rt_dispatch`, so the resolver runs the hooked
  function's original. Vanilla code byte-identical (`check_vanilla.sh` 0). The Makefile's `gen-codemod` generates the
  vanilla subsdk0 a fresh `make codemod` was missing.
- 5a9177e `ODYSSEY_TRACE_IPC=1` (one line per service command) and an `ssl` trace stub (`ODYSSEY_SSL_TRACE=1`): dev
  switches for any online code.
- **Two SR-1.0.0 clients on a local server:** `~/sopr-test-sr-a` and `-b`, each with a copy of a 1.0.0 save, on
  Sanae6's SmoOnlineServer at 127.0.0.1:1031 at the same time. Both connected, each shows the other's puppet with its name
  tag, the mod's debug menu works (ZR + Up; ZL + Right = the other player's page: online, same stage, live animation), no
  crash.
- **Checkpoint sync works (2026-11-30):** `sh tools/smoo/sync_test.sh <outdir>` places client A on Cap Kingdom's
  Top-Hat Tower flag (`ODYSSEY_TEST_PLACE`; positions from the stage map). A shows "You got the checkpoint Top-Hat
  Tower", its mod log "Sending packet: Checkpoint Get"; B's mod log "Received packet ... Type: 14 ... Checkpoint Get" and
  B's event log "SrA got the checkpoint Top-Hat Tower" (no "dropping" from its handler). The mod's own log comes from
  `tools/smoo/modlog.py` (the mod connects to a log server on 127.0.0.1:3080).
- **Regional coins: verified 2026-12-01** (Cascade, below in "Restart game, the players' build ..."). Earlier: in scenario 1 (the test saves) Cap Kingdom has no purple coins; warped to scenario 2
  (`ODYSSEY_WARP=CapWorldHomeStage::2@700`) and placed at two coin groups' map positions, A collected none (no coin in
  sight, counter 000, no packet). The positions may be relative to a parent, or the coins need more than the scenario.
  Next: place by a coin actor's live position, or a save in a kingdom where they are plainly reachable.
- **One smoo.it live session (owner-approved, once; ask again before any other):** client A as "RecompTest" on
  `schwegelbin.smoo.it:1027` for 3 minutes: "Socket Connected", 1/8 players, no socket errors, clean disconnect.

- **Kingdom tour (2026-11-30):** one SR client connected to the local server, flown with
  `ODYSSEY_WARP=world:<kingdom>@<frame>;...` from Cap to Cascade, Sand, Wooded, Metro, Seaside and Luncheon in 5 minutes
  (A pressed every second for the Odyssey's first-flight tutorial): every kingdom loaded, no crash, no socket error,
  59 FPS a minute on average (worst frames ~0.55 s: the kingdom loads).

**Findings**
- LibHakkun 6c232a22 (SR's pin): OS edges unchanged (`test-codemod-os` 71/71 with SR). Hook backups are a static
  5-word block per hook that relocates the overwritten word; all 30 SR trampoline targets start with a plain
  instruction, so they are `{original, B T+4}` and the runtime's resolver needs no change.
- Servers: smoo.it (api.smoo.it/servers.json) lists ~15 public servers, ports 1027-1029, running Sanae6's
  SmoOnlineServer. SR-1.0.0 keeps the vanilla packet types 0-12 and header; its types 13-16 (regional coins,
  checkpoints, moon rock, game start) are unknown to that server: its handler logs `KeyNotFoundException: '14'` and then
  broadcasts the packet anyway (Server.cs, catch then Broadcast), so they sync between SR players without server state
  (seen for the checkpoint, type 14). KleinTimmi/Smoo-Plus-Server master has the speedrun packet set too.
- SMOO's `VersionList.sym` calls build `b424be15...` 1.3.0 (the update this PC's packages hold; the runtime labels it
  "v1.4.1"). SR-1.0.0 itself is built for game 1.0.0 only.

- Scripted input in zsh: build `ODYSSEY_INPUT` strings with braces or outside the shell. `"$f:A:6"` in zsh is the `:A`
  modifier (absolute path), so `900:A:6` became `<cwd>/900:6` and no button was ever pressed: that, not the runtime, was
  the "scripted input doesn't reach the 1.4.1 Update Notifications screen" gap of the earlier session.

**Test setup on this PC**
- `~/sopr-test-sr-a`, `~/sopr-test-sr-b` (SR clients, game 1.0.0 via `extracted -> ~/sopr-test-100/extracted`, each
  with a save and a warm shader cache): start them **from the checkout** (the manifest is found relative to the working
  folder) with `ODYSSEY_GAME_LIB=$PWD/build/sr/odyssey_game.so` (the modded library is
  `build/sr/odyssey_game-552e8cb3.so`). The app works in the data root, so screenshots land in `<root>/build/frames`.
- `~/sopr-test-100` / `-100b`: 0.6.0-pre clients.
- Local servers: Sanae6/SmoOnlineServer c1ef321 on 127.0.0.1:1031, Smoo-Plus-Server 0.5-pre on 1027, both built in a
  session scratchpad (gone after a reboot; rebuild with `DOTNET_ROLL_FORWARD=Major`).
- Every app run needs `ODYSSEY_DATA_ROOT` (dev switches too); the owner's `~/.local/share/power-moon-recomp` is never
  used.


**A first boot without a save crashed SR-1.0.0 (a bug in the mod; worked around since 2026-11-30, below).** On a data root with an empty `save_0`,
client A connected and then took `signal 11 accessing 0` in the mod's `SpeedbootLoad::getStageName()`
(`src/speedboot/SpeedbootLoad.cpp:79`, lifted `f_700381fc30`, guest lr 0x700381fc70) at frame 2:
- the mod's loading screen calls `GameDataFunction::getNextStageName()` every frame of its Decrease nerve and wraps the
  result in a `sead::SafeString` whose `isEmpty()` reads the first byte;
- the game's own `GameDataFile::getStageNameNext()` (main+51e28c) returns NULL when the next-stage string is empty, and
  `GameDataFile::initializeData()` (main+5184a0, the `strb` to `[x19, #0x870]`) empties it on a file with nothing loaded.

With any existing 1.0.0 save the same build boots straight into `CapWorldHomeStage` (frame ~400, 60 fps). A Switch
has nothing mapped at address 0 either, so the mod likely crashes there too on a new save (not checked: no Switch).
The bug is in the mod's source (SR's `getStageName` dropped 0.6.0-pre's NULL check; upstream `speedrun-clean` still has
it), so a Switch likely crashes the same way.

**Worked around (2026-11-30):** gen.py wraps SR's import stub for `getNextStageName` (subsdk4 + 0x8cdc0,
`tools/odyssey_patches.py` ORIGINAL_WRAPPERS_REL_BY_BUILD, key `sha256:552e8cb3`: the official `subsdk4`'s file hash)
with `runtime/hle/smoo_fixes.c`: at the loading screen's two calls only (return addresses + 0x1fc70 / + 0x1fed4) a NULL
answer becomes an empty string, which the mod already treats as "fall back to the current stage" (0.6.0-pre's
behaviour). The mod's third caller (`HakoniwaSequenceSpeedboot::exeLoadStage`) checks NULL itself and still gets it.
Verified: a data root with no save
boots through the loading screen (100%) to the new game's "Start / Start in Assist Mode" page, connected to the local
server; the log says `[codemod] SMOO-Plus SR-1.0.0: the loading screen asked for the next stage of a save with none`.
Vanilla generation byte-identical (`check_vanilla.sh` 0). Needs a regenerated subsdk4 (`make codemod ...`).

**Our fork's build (`SR-1.0.0-recomp`, 2026-11-30):** the same release from our SMOO-Plus fork
(github.com/mitch030504/SMOO-Plus, branch `sr-1.0.0-recomp`, 380f69d = the official tag 5d625adb + SpeedbootLoad's NULL
check and CI changes; its LibHakkun submodule ee22cec1 = 6c232a22 + `MapUtil.cpp`'s 64 KB-congruent alias address). The
crash is fixed in its source, so it needs no runtime workaround. Its own `subsdk4` (sha256 `fe0c76d5...`) is a known
code mod beside the official one, "SMOO-Plus SR-1.0.0 (recomp fork)", with manifest
`data/mods/smoo-plus/SR-1.0.0-recomp.json` (`tools/mod_sites.py --release SR-1.0.0-recomp`): 39 sites, the same list as
the official manifest's. The first-boot wrapper above is keyed by the module file's sha256 prefix
(`sha256:552e8cb3`, the official `subsdk4`), not by gen.py's `sdk910d1` build name, so it cannot apply to this build or
another binary with that embedded SDK version.

**Also seen:** a client still doing its one-time shader preparation (a fresh data root) ignored `timeout`'s SIGTERM and
played on; a second SIGTERM ended it. Warm the cache (one run) before timed multi-client tests.

## Forks, the players' build and Windows (2026-11-30, later)

**Owner decisions:** live testing on public smoo.it servers is allowed; any change to SMOO-Plus goes in a fork under the
owner's GitHub account (mitch030504); Windows is required, built by GitHub CI on the owner's fork of this project
(`ci/smoo-plus`; the original repo is read-only for the owner) and tested here under Proton-GE Latest.

**Forks (github.com/mitch030504/...):**
- `SMOO-Plus`, branch `sr-1.0.0-recomp`: tag SR-1.0.0 + the first-boot NULL check in `SpeedbootLoad::getStageName` +
  CI repairs (LibHakkun's stdlib-19.1.0-3 release is gone: -2 through the GitHub API, its libc.a's abort.o dropped;
  `ubuntu-24.04`, as apt.llvm.org has no LLVM 20 for newer Ubuntu) + LibHakkun from the fork below. Its CI builds the
  mod (artifact `build`: SMOO-Plus-Speedrun.nso = exefs/subsdk4, main.npdm). Branch `sr-1.0.0-ci` = the tag + only the
  CI repairs: its build is not byte-identical to the official one (628,477 vs 628,591 bytes: the toolchain and stdlib
  differ), so a fork build is a known mod of its own (sha256, manifest).
- `LibHakkun`, branch `recomp-win-alias` (6c232a22 + one change): `mapRoToRw` picks an RW-alias address congruent to the
  source modulo 64 KB with the 64 KB-rounded span free (Windows views start on 64 KB boundaries); on a console any page
  works, so nothing changes there.
- `super-odyssey-pc-recomp`: Actions on; `ci/smoo-plus` builds the Windows zip and the AppImage.

**The players' build makes the mod's library** (cf30f3f, runtime/gamebuild.c): with a known code mod on, the setup
generates subsdk4 (--br-all) and main/sdk again with the manifest's sites and links `odyssey_game-<sha8>` beside the
vanilla library (both in one run when the vanilla one is missing; only the mod's when the vanilla one is current).
Verified on Linux with SR-1.0.0: 752 files / 14 min from nothing, 442 / 10.5 min for the mod's alone; the app loads it by
itself and plays online. The packages now ship `data/mods/smoo-plus/*.json` (eae4a78).

**DNS by name fixed** (e447376): the SDK reads hostent addresses with ntohl, so sfdnsres sends them byte-reversed (as
for addrinfo). Before, `piplup.smoo.it` (87.106.63.108) was dialled as 108.63.106.87. Live: two recomp SR clients on
`piplup.smoo.it:1028` by name, checkpoint sync seen in B's event log.

**Windows code mods** (f9fa948, runtime/platform/windows_mem.c): with a known code mod on (codemod_peek, before the
reservation), the guest window is 64 KB placeholders; module images are pagefile sections, an RW alias is a second view
(MapViewOfFile3) where the alias address is congruent to the source modulo 64 KB - the LibHakkun fork's builds only. The
official builds' aliases aren't congruent: under Proton the official SR-1.0.0 killed the app at boot (`FATAL: svc 0x74:
no alias of 0x6fff000000+0x2000 at 0x708142f000`); since e4d03f2 it is refused before the reservation (MOD_CODE_NEEDS_OS:
the game runs vanilla, the menu and the log say why, and the mod's library is not built; the recomp fork's build of the
same release runs). `make test-win-alias WINE=<Proton-GE wine>`: 27 checks under Wine 11. Not yet seen on real Windows.

**Testing the Windows build under Proton-GE** (2026-11-30, GE-Proton11-15): `~/sopr-test-win/run.sh <app dir> [args]`
(prefix `~/sopr-test-win/pfx`; data root `Z:\home\mitchell\sopr-test-win\root` unless `ODYSSEY_DATA_ROOT` is set; the log
is written next to the exe; `wineserver -k` with that prefix after a timed run).
- *The game-code build:* the bundled zig 0.17.0 fails every compile under Wine (`checking cache failed: manifest_create
  Unexpected`). zig's cache locks its manifest with `NtLockFile(..., IoStatusBlock, ...)`, and Wine's NtLockFile returns
  STATUS_NOT_IMPLEMENTED (0xC0000002) whenever an IO status block, key or APC is passed (`~/sopr-test-win/wp-proof/
  locktest.c`); zig 0.16.0 and 0.17.1 fail the same way. `zig clang` (no zig cache) and `zig lld-link` work there, and so
  does llvm-mingw's clang. Test workaround (the supported "source checkout with its own clang" path):
  `ODYSSEY_CC='Z:\home\mitchell\sopr-test-win\llvm-mingw-ucrt\llvm-mingw-20261117-ucrt-x86_64\bin\x86_64-w64-mingw32-clang.exe'`
  (llvm-mingw 20261117 UCRT, sha256 checked against GitHub's digest). Vanilla: 421 files in 478 s; the SR mod's library:
  442 files in 583 s. Real Windows is unaffected (zig works there); only Wine/Proton players would need a change.
  **Fixed 2026-12-01 (575f56e):** under Wine (ntdll's `wine_get_version`; `ODYSSEY_ZIG_CLANG=1/0` forces it) gamebuild.c
  runs the bundled zig as `zig clang` with the flags zig 0.17.0's `zig cc` gives clang for x86_64-windows-gnu - the
  objects are byte-identical to zig cc's (checked on generated files, a cold one, a 28,000-line one, gamelib_entry.c,
  CPU levels x86-64-v3 / v2 / sandybridge; the release's zig.exe under Wine too). `ODYSSEY_GAME_PRINT_CC=<file>` logs
  a file's compile command (to re-derive the list after a zig update).
- *Speed:* the first two minutes (boot, title, loading) run at 2-3 FPS under Proton on this PC (Ryzen 9950X3D, RADV),
  mostly idle (perf: ~0.2 of a core busy in all) - a wait, not CPU. Upstream's own v1.0.8 Windows release does the same
  (1.4-1.5 FPS, same prefix and compiler), and so does Proton's fsync instead of ntsync, so it is not this branch's
  (fsr4-steam-deck.md saw ~8 FPS on a Deck). Later, in Cap Kingdom with SMOO-Plus, 11-17 FPS (minutes 2-4). Proton is good
  for functional checks here (setup, loading, mods, connect), not for speed.
- *The fork build on Windows* (CI zip of 01f9531): the setup builds both libraries (754 files, 565 s); at boot all 11 RW
  aliases map (`[kernel] MapProcessMemory ... (a code mod's RW alias)`: the placeholder / section-view path works in the
  app) and the mod's trampolines resolve. Then `nvos InitCheck: Use of nv::InitializeGraphics is required` (an SDK
  abort): the mod's NVN addon got the real driver's `nvnDeviceInitialize` (0x70042bff2c) from `nvnBootstrapLoader`'s
  original. Cause: gen.py gives a code mod's sdk the host's HLE bodies (nifm, swkbd, NVN bootstrap) from the
  `HLE_FUNC` names it finds by walking `../runtime` next to itself - which only a checkout has. Every packaged build
  (Windows zip, Linux AppImage, macOS) generated the mod's sdk without them (the Windows DLL's `f_70042f05ec_original`
  is the lifted console body; a checkout-built library's calls `hle_lookup_impl`). The Linux "players' build" test
  above used the checkout's generator, so it didn't show. The same fork build on Linux (checkout-built library): Cap
  Kingdom with the mod's "1P Speedrun SR-1.0.0" HUD, connected. Fixed in 45d63c1: the packages ship the names as
  `gamelib-src/hle_funcs.txt` (tools/hle_funcs.py), gen.py reads them with `--hle-funcs` and refuses a code mod's sdk
  without them (`make test-hle-funcs`). With that package (CI of ce7f1a4): the Windows build's mod sdk has the HLE
  original, NVN initializes, the mod connects to the server and Cap Kingdom runs with the "1P Speedrun SR-1.0.0" HUD
  (5 minutes, no crash) - with no settings.byml in the save. With one, the mod read it, later deleted it to rewrite it,
  and the SDK's DeleteFile aborted (0x1f4002): fs.c never closed a guest file's host fd (upstream too; Linux can delete
  an open file, Windows can't). Fixed in b81f58d (IFile / IDirectory on_close; EACCES -> TargetLocked;
  `make test-fs-hostfs`).
- *After b81f58d* (CI zip): with settings.byml in the save the mod reads, deletes and rewrites it - no crash in 5
  minutes, the libraries of the previous package reused (fs.c isn't in GAMELIB_ID). **Windows + Linux on one server**
  (local Sanae6 server, 127.0.0.1:1031): each mod receives the other's Player Connect (Windows: the Linux player's tag
  and capture info; Linux: the Windows player's costume and game info), and the Linux client's screen shows "SrWin
  connected", the Windows player's Mario with its name tag and "2P Speedrun SR-1.0.0". No FATAL on either side.
- *The official SR-1.0.0 on Windows* (same package): `[mods] ... its code mod can't run on Windows ... use the recomp
  fork's build`, the vanilla library loads, no alias, no crash.

**Restart game, the players' build on both systems, live smoo.it (2026-12-01)**
- *Players' build, Linux:* the CI AppImage of b81f58d on a data root with no libraries: `--prepare` built the vanilla
  and the fork mod's library with its own zig (754 files, 503 s); the mod's sdk has the HLE nvnBootstrapLoader;
  connected to the server. *Windows (Proton):* the CI zip of 6f70308, empty data root, no ODYSSEY_CC: the bundled zig
  (clang mode, above) built both libraries (754 files, 537 s). Before 6f70308 the mod's library failed at
  `main_sites.c` (`'stdio.h' file not found`): the release's slim zig (tools/zig_slim.sh) kept only the headers cpu.h,
  simd.h and gamelib_entry.c need, and a code mod's `<module>_sites.c` includes `<stdio.h>` - on real Windows as well
  (earlier Windows tests used llvm-mingw's full headers). zig_slim.sh now probes every `#include <...>` the generator
  can emit and its CI check compiles them with the slim copy.
- *"Restart game" (in-place reboot), four bugs, all platforms unless noted:*
  1. With SMOO-Plus connected it hung forever: the mod's receive thread sat in a host `recv()` on a blocking socket and
     nothing shut the sockets before every thread had stopped (bsd.c's comments described a hook that never existed).
     0f74aa3: `rt_unwind_hook` - kernel_stop_threads runs bsd_reboot_stop as unwinding starts (Linux: shutdown wakes
     the call; Winsock: closesocket cancels it, measured under Wine).
  2. Linux only, **vanilla too**: `signal 11` in the audio mixer (renderer_tick -> adpcm_next): backend_reset unmaps the
     placed guest heap (VK_EXT_map_memory_placed) before the audio_reset hook stopped the mixer. d40c2bd: teardown
     quiesces the host threads that read guest memory first (audio mixer and audout, render queue, frame
     interpolation, shader jobs).
  3. The mod didn't run after the restart: the loader's host-data table (g_pAutoLoadList) survived the reboot, the
     second registration was refused and LibHakkun got no module list. e700a03: runtime/loader_hostdata.c, reset hook.
  4. Smaller: fs host handles still open at the restart leaked and stayed locked on Windows (a5f0126); hle_override
     appended a debug hook's entry again on every boot (47c6b15).
  Verified: Linux vanilla, two restarts in one run (72 / 111 ms); Linux with the mod (155 ms; aliases mapped again,
  reconnected, Cap Kingdom with the HUD); Windows with the mod on the player-built root (400 ms, same).
- *Server gone and back* (Linux, a second Sanae server killed for 35 s): the mod logs "Receiving Packet Failed", retries
  every few seconds, reconnects when the server is back; the game keeps running.
- *Windows kingdom tour* (CI zip of b81f58d, mod connected): Cap -> Cascade -> Sand -> Wooded loaded, ~58-60 FPS under
  Proton once the caches are warm (the 2-3 FPS at boot above is a cold-cache figure).
- *Cross-play with a restart:* Windows (player-built root) + Linux on the local server, the Windows client restarting at
  frame 1500: the Linux screen shows "SrWin connected / SrWin disconnected / SrWin connected", SrWin's Mario and tag,
  "2P Speedrun"; the Windows client is back in Cap Kingdom with the mod's HUD and receives the Linux player again.
- *Live smoo.it* (owner-approved): Windows (RecompWin) and Linux (RecompLin) on `piplup.smoo.it:1028`, the server asked
  for and typed by name (sfdnsres), ~3 minutes: each receives the other's Player Connect; the Linux screen shows
  "RecompWin connected", its Mario with the tag and "2P Speedrun SR-1.0.0". No FATAL on either side.
- *Regional-coin sync, Linux -> Windows:* client A (Linux) flew to Cascade (`ODYSSEY_WARP=world:WaterfallWorldHomeStage@900`,
  A pressed through the first flight) and was placed on purple coins from the stage map (scenario 1 has them there:
  `CoinCollect` obj1106/1107/1109 at (608..820, 800, -1103..-1315), obj2041/2042); B (Windows, Proton) idled in Cap
  Kingdom. A's mod log: "Sending packet: Regional Coin Collection" x2; B's: "Received packet ... Type: 13 ... Regional
  Coin Collection" x2, and B's screen shows "CoinLin got ... Cascade Kingdom regional coins". (Cap Kingdom's scenario 1
  has no purple coins: why the earlier try there found none.)
- *Real Windows (CI run 46597936125, windows-2022, ff1d915):* `make test-win-native` natively - the guest window's
  placeholders / RW aliases / reboot reset 27/27; a blocked Recv and Accept woken by the reboot's stop in 160 ms
  (Winsock); fsp-srv: DeleteFile while the file is open -> 0xe02 (TargetLocked), after the guest's close and after a
  reboot -> 0, folders too (42/42); `wine_get_version` absent (the setup uses `zig cc`). tools/zig_slim.sh built the
  slim zig there with 35 headers (stdio.h included) and its end check compiled them.
- *Mismatched display settings (2026-12-01, two clients on the local server, Linux):* 120 FPS + 21:9 + 2x resolution
  against 60 FPS + 16:9 + handheld + 50%, and swapped; 4:3; 120 FPS 16:9. Connection, checkpoint sync and the event log
  work across them; name tags sit on the right Mario at 16:9, 21:9 and 4:3; the mod's Debug Menu draws and pages at every
  one (it is fixed-size ImGui: small on a 5120-wide internal picture - the mod's own). The other player's Mario moves
  smoothly at 60 and at 120 FPS, the in-between draws included (8 consecutive 120 FPS frames: steady). A first look
  suggested it jittered: that was the test - each screenshot stalls the presenter 0.25-0.5 s while the other client,
  in real time, reversed direction every 0.67 s; a logging proxy showed the positions sent and received are smooth
  (~10 units per packet at 60 Hz, identical on both sides), and a straight walk shows no jitter. Once (one run, five
  120 FPS frames) A's coin counter was half drawn; four repeats with the same settings and timing and upstream itself
  never showed it - not reproducible. Frame generation (Windows only): under Proton FSR frame generation + the FSR 3
  upscaler crawls at 1-5 FPS and never engages, the vanilla game the same - not testable here, needs a Windows PC.
- macOS (2026-12-01): the Mach VM aliases and the start-up reservation tested natively on GitHub's Apple Silicon
  runner (`make test-mac-native`, 43 checks; macos-build.yml runs it), the runtime compiles and the DMG builds. A probe
  on macOS 15.8 and 26.7 found the reserved range that kept the app with the rtld slot at 0x6FFF000000 from starting.
- *Not verified:* playing on a Mac (no Mac here: the mod's menus through Metal, a connection); the whole game with a GPU on real Windows hardware (none here: the game ran
  under Proton, the Windows-specific runtime parts natively on the CI's Windows machine).

## 0.6.0-pre as the downloaded build (2026-12-18, issue #301)

The gamemode support the issue asks for is the full mod, which the 0.6.0-pre line has and
speedrun-clean (SR-1.0.0) does not. Owner's constraint: one mod, compatible with the existing
servers - so the 0.6.0-pre line was kept and brought to the server's protocol instead of adding a
second build.

- Source: upstream `48ec5e9` (the 0.6.0-pre release commit), branch `0.6.0-pre-recomp` in
  mitch030504/SMOO-Plus. `tools/mod_sites.py --release 0.6.0-pre` on it gives the same 51 sites as
  `data/mods/smoo-plus/0.6.0-pre.json` (0 differences), so the manifest is unchanged.
- Wire protocol: at that commit the PacketType enum already matches Smoo-Plus-Server's for the
  shared types (the mod's own types follow GAMESTART). The one mismatch was CLIENTINIT, which
  carried a 0x20-byte version string the server doesn't send: removed (the version is no longer
  read or shown).
- LibHakkun: `recomp-alias-060` (mitch030504/LibHakkun, d1822702 + the 64 KB-congruent `mapRoToRw`
  change), so the aliases work on Windows too.
- Build: the repo Dockerfile's devkitPro step fails on current `ubuntu:24.04` (`/etc/mtab` already
  exists; `ln -sf`), and apt.devkitpro.org refused this host, so the build ran on the
  `devkitpro/devkita64` image with clang 19 + lld 19 and LibHakkun's stdlib
  (`gh release download stdlib-19.1.0-2 -R fruityloops1/LibHakkun`), as the CI workflow does.
- Release: `0.6.0-pre-recomp.1` (`subsdk4` sha256 `6c6a759d...`, zip `66727d50...`), now what
  Settings > Online pins (runtime/codemod.h).
- Verified in the recomp on Linux: the mod boots, connects to a Smoo-Plus-Server, two clients see
  each other (name tags), the debug menu opens (ZR + Up, held), and Hide and Seek toggles
  (L + Down) with its overlay on. The pause menu did not open from injected Return in these runs;
  the mod's own gamemode shortcut did, so the mode is controllable without it.
