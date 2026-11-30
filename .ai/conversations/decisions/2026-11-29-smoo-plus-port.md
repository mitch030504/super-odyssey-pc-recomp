# Decision: SMOO-Plus port approach (lift the official binary)
Date: 2026-11-29
Agent: claude
Status: accepted

## Context
The owner wants online multiplayer (SMOO-Plus) in the recomp, with recomp, Ryujinx and Switch players together.

## Decision
- Upstream SMOO-Plus/SMOO-Plus (not the Kgamer77 fork); release 0.6.0-pre first; game 1.0.0 first (1.4.1 later).
- Run the **official release `subsdk4`**, lifted like the game's modules (no rewrite); patched instructions become live
  sites checked in generated code; LibHakkun's OS edges (rtld list, svc 0x74/0x75) emulated.
- Test copy extracted from the owner's v0 NSP (read-only); never the owner's install.

## Rationale
The same binary as console/emulator players keeps protocol and behaviour identical; the mod subclasses game classes,
so it has to be guest code.

## Alternatives Considered
- Rewrite the mod natively — loses protocol parity, huge effort.

## Consequences
- Code-mod machinery (`runtime/codemod*.c`, `rtld.c`, `gen.py --sites/--br-all`, `make codemod`); Linux only for now.
- Details: docs/SMOO-PLUS-PORT.md.
