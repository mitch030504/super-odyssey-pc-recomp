## New

- **This is the SMOO fork: Super Odyssey PC Recomp SMOO 1.1.0.1** - upstream's 1.1.0 plus the SMOO-Plus online co-op line, shipped as an app of its own. Its own name, its own data folder (Windows: its own program folder; Linux: `~/.local/share/super-odyssey-pc-recomp-smoo`; macOS: `~/Library/Application Support/io.github.mitch030504.superodysseyrecompsmoo`) and its own updates from this repository ([mitch030504/super-odyssey-pc-recomp](https://github.com/mitch030504/super-odyssey-pc-recomp)). It never reads, moves or deletes an upstream install's data, so both can sit on one PC. Everything in [upstream's 1.1.0 notes](release-notes-1.1.0.md) is included; the 4th number is the fork's own.
- **SMOO-Plus online co-op**: the recomp fork build of **SMOO-Plus SR-1.0.0** ([release `sr-1.0.0-recomp.1`](https://github.com/mitch030504/SMOO-Plus/releases/tag/sr-1.0.0-recomp.1)) runs as the game's fourth module. Mods > Open mods folder, unzip it there (one folder, `SMOO-Plus-SR-recomp`) and switch it on in **Mods**. It needs game version **1.0.0** (not 1.4.1). Two recomp clients have played together on a local server and on `smoo.it`, with checkpoints and regional coins syncing between the players (regional coins seen live from a Linux to a Windows client).
- **Mods > Online**: the public **smoo.it server list** (about 15 servers, ports 1027-1029; the mod's own server keyboards come filled in with the pick), **Player name**, and a host and port that can be typed in.
- **Code mods**: a known `subsdk4` is lifted like the game's own modules and loaded as a fourth guest module at its own address, with its live patch sites checked by the generated code (an empty manifest leaves the game code byte-identical). The Mods tab names it, switches it on and off, and says why a mod can't run (unknown, a different game version, or one this OS can't map). **Restart game** loads it again.
- **The package carries what a code mod needs**: the mod manifests (`data/mods/smoo-plus/`), the runtime's HLE function names for the mod's `sdk` (so a packaged build, not just a source checkout, can build it), and the setup builds the mod's library beside the vanilla one from the player's own game files on Windows and Linux.
- **Windows: code mods** (played under Proton; the Windows memory code is tested natively on Windows in CI) - the guest window is taken as placeholders, module images as sections, the mod's RW alias as a second view of the image (LibHakkun's own alias scheme). A code mod whose alias this OS can't map is refused with a message before the boot instead of dying at it.

## Fixed

- **"Restart game"**: no longer hangs on a blocked socket call, no longer crashes on Linux while host threads read guest memory the renderer is dropping, and the mod loader starts the mod again after the restart instead of remembering the old run.
- **Files after a reboot or a close**: a guest file's or folder's host handle is now closed with it (on Windows, a file that had been read could not be deleted before), and an in-place restart closes the handles the game still had open.
- **Servers by name**: `sfdnsres` now hands the SDK its addresses in the order the SDK reads them, so `piplup.smoo.it` is dialled as itself and not byte-reversed - this is what made smoo.it servers work by name.
- **The mod's own menus**: a bound texture pool's first handle is a real texture when one is there, so SMOO-Plus's ImGui menus show.
- **Windows builds of the game code**: the slim `zig` the packages ship compiles as `zig clang` with `zig cc`'s flags under Wine/Proton (byte-identical objects; real Windows keeps `zig cc`), and it ships every header the generator can emit (a code mod's library needed `stdio.h`).
- **The modded library's id** covers the runtime's `HLE_FUNC` names a mod's `sdk` takes, so a packaged build's mod library is accepted like a source checkout's.

## Notes

- **Windows was tested under Proton** (Proton-GE, on Linux): vanilla boot, the mod connecting, Cap Kingdom, settings rewrite, and cross-play with a Linux client. The Windows-specific runtime tests run natively on real Windows in CI, but the whole-game run on real Windows is still to do. **Linux**: AppImage and source builds, two clients on a local server and on smoo.it.
- **Upstream 1.1.0's own notes** apply unchanged: [release-notes-1.1.0.md](release-notes-1.1.0.md).
- The data folder, settings and saves of the upstream app are not touched by this one; a new install starts empty.
