# Decision: SMOO-Plus moves to the official SR-1.0.0 release
Date: 2026-11-30
Agent: claude
Status: accepted (owner)

## Context
The owner asked to adapt to SMOO-Plus's latest commit. Research: default branch `hakkun` head 4ca07c86 (2026-05-07) has
no official build (CI artifacts expired), changed the cap packet layout (incompatible with 0.6.0-pre players) and has
no matching server release (server master numbers packets differently).

## Decision
Switch to **SR-1.0.0** (2026-07-28, `speedrun-clean`, official Switch/Emulator zips). 0.6.0-pre stays recognised
(Claude's call: already done and tested).

## Rationale
Official builds keep cross-play with Switch/Ryujinx players; a matching server exists.

## Alternatives Considered
- Latest commit built from source — only players on the same self-built build could play together.
- Stay on 0.6.0-pre only — owner chose the newer release.

## Consequences
- SR-1.0.0 is speedrun-only (no gamemodes, twists or capture sync). Steps: docs/NEXTENDO.md Part A.
