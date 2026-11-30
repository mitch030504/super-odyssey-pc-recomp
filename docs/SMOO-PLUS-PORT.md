# SMOO-Plus in the recomp (design, 2026-11-29)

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
