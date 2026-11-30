# Decision: SMOO-Plus co-op uses the public smoo.it servers (not Nextendo)
Date: 2026-11-30
Agent: claude
Status: accepted (owner: "that is fine then. just use the smoo.it servers")

## Context
The owner wanted "everything over multiplayer", SMOO-Plus co-op included, over Nextendo. Research: Nextendo's Super
Mario Odyssey server only stores Balloon World data (no live session/lobby/P2P); SMOO-Plus speaks its own protocol to
SMOO servers; SR-1.0.0 targets game 1.0.0 while Nextendo accepts only "1.4.1".

## Decision
SMOO-Plus co-op connects to the public servers listed by smoo.it (api.smoo.it/servers.json; Sanae6's vanilla
SmoOnlineServer). The recomp offers the list in Mods > Online > Server and fills the mod's server keyboards with the
pick (commit 3e0602d). Nextendo stays the target for the game's own online (Balloon World, rankings) on 1.4.1.

## Consequences
- SR-1.0.0's extra packets (13-16) are forwarded by vanilla servers but not kept as server state.
- Live tests on smoo.it join real public servers: ask the owner before each.
