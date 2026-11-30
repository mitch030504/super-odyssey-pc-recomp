# Current Plan

## Active Work
**Nextendo Network client + SMOO-Plus SR-1.0.0** (branch `smoo-plus`): approved by the owner 2026-11-30, not started.
- Plan: `docs/NEXTENDO.md` (full steps, sources, verification)
- Background: `docs/SMOO-PLUS-PORT.md` (the code-mod machinery this builds on)

## Task Status
| Task | Status | Agent | Date |
|------|--------|-------|------|
| SMOO-Plus 0.6.0-pre port (lift, live sites, OS edges, networking) | done | claude | 2026-11-30 |
| Two recomp clients + ImGui menu + Online/Player name menu + `make codemod` | done | claude | 2026-11-30 |
| Feasibility: SMOO latest commit / Nextendo admission | done | claude | 2026-11-30 |
| A1 SR-1.0.0 release + source into `.refs/`, LibHakkun diff, OS edges re-check | pending | — | — |
| A2 SR-1.0.0 manifest via `tools/mod_sites.py` → `data/mods/smoo-plus/SR-1.0.0.json` | pending | — | — |
| A3-A4 CodeMod table entry + `make codemod` build | pending | — | — |
| A5 server pairing (KleinTimmi master vs Sanae6) + local server | pending | — | — |
| A6 bring-up: boot, menu, two clients, checkpoint/coin sync | pending | — | — |
| B-prep 1.4.1 test copy (read-only from NSP + update) | pending | — | — |
| B0 spike: trace SMO 1.4.1's online flow (services, hosts, jku/JWKS?) | pending | — | — |
| B1 DNS redirection (`sfdnsres.c`) | pending | — | — |
| B2 `ssl` service on vendored mbedTLS, Nextendo roots pinned | pending | — | — |
| B3 Nextendo account client (`runtime/net/nextendo.c`: OAuth PKCE, nx2 token, catalog) | pending | — | — |
| B4 `acc` id_token (RS256 JWT with `nnex`, `tv`) | pending | — | — |
| B5 nifm/friends as needed; B6 menu (Nextendo account) | pending | — | — |
| Live Balloon World test with the owner's account | blocked | — | — |

## Blockers
- Live Nextendo tests need the **owner** to create a Nextendo account (verified e-mail, linked Discord) and register a
  public app (`game.matchmaking`, redirect `http://127.0.0.1/callback`), then hand over the client ID.
- Unknown until B0: whether SMO verifies the BAAS id_token locally (would need Nextendo's guidance for third-party keys).

## Key Decisions
- SMOO-Plus → SR-1.0.0 (0.6.0-pre stays recognised) → see `decisions/2026-11-30-smoo-plus-sr-1.0.0.md`
- Nextendo client for game 1.4.1, own implementation (Nextendo code is PolyForm Shield) → see `decisions/2026-11-30-nextendo-client.md`
- SMOO-Plus port approach (lift the official binary, live sites) → see `decisions/2026-11-29-smoo-plus-port.md`
