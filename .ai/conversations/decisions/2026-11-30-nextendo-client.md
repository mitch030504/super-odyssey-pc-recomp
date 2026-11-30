# Decision: make the recomp a Nextendo Network client (game 1.4.1)

> **Superseded 2026-11-30 (~21:00):** the owner dropped Nextendo support and the code was removed (491d1be). See
> `2026-11-30-nextendo-dropped.md`.

Date: 2026-11-30
Agent: claude
Status: accepted (owner)

## Context
The owner wants "the entire thing Nextendo compatible". Nextendo's signed game catalog accepts Super Mario Odyssey at
exactly 1.4.1 (Luigi's Balloon World online). Third-party clients are admitted via a public app on the Nextendo
Developers portal with the `game.matchmaking` scope (24 h nx2 game tokens).

## Decision
Implement the client side ourselves per Nextendo's integration guide: OAuth PKCE sign-in + nx2 token, `acc` RS256 id_token
with `nnex`/`tv`, DNS redirection in `sfdnsres`, a new `ssl` service on vendored mbedTLS with Nextendo's roots pinned
(no "accept any"), signed-catalog version check. Off by default (G5). The owner registers the account/app; Claude never
creates accounts. Start with a trace spike (B0).

## Rationale
The version Nextendo accepts is the recomp's main version; the guide documents everything a third-party client needs.

## Alternatives Considered
- Reuse Ryujinx-Nextendo code — PolyForm Shield, not compatible with copying into this MIT project; reference only.
- Disable TLS verification — explicitly rejected by the guide and unsafe.

## Consequences
- New code: `runtime/services/ssl.c`, `runtime/net/nextendo.c`, `third_party/mbedtls`, Ed25519 verifier.
- Risk: if SMO verifies the id_token locally (jku), third-party signing needs Nextendo's guidance. Plan: docs/NEXTENDO.md.
