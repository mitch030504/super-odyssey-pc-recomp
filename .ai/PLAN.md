# Current Plan

## Active Work
**Nextendo Network client + SMOO-Plus SR-1.0.0** (branch `smoo-plus`): phase 1 done 2026-11-30; phase 2 ready.
- Plan + Progress + Next: `docs/NEXTENDO.md`. Background: `docs/SMOO-PLUS-PORT.md`.
- Owner decisions 2026-11-30: SMOO co-op on the smoo.it servers; Claude orchestrates opencode workers; no Steam Deck.

## Task Status
| Task | Status | Agent | Date |
|------|--------|-------|------|
| SMOO-Plus 0.6.0-pre port, two clients, menu, `make codemod` | done | claude | 2026-11-30 |
| A1 SR-1.0.0 release + source, LibHakkun 6c232a22 diff | done | claude | 2026-11-30 |
| A2 SR-1.0.0 manifest (99470b1) | done | claude + W-A | 2026-11-30 |
| A3 known mod (69ba54d), A4 modded library + backup-call fix (39cf764) | done | claude | 2026-11-30 |
| A5 servers: smoo.it public list + picker (3e0602d); local Sanae6 server for tests | done | claude + W-D | 2026-11-30 |
| A6 bring-up: one SR client connects locally | done | claude | 2026-11-30 |
| A6 two SR clients, mod menu, checkpoint/coin sync; smoo.it live (owner OK) | pending | — | — |
| B-prep 1.4.1 test copy (`~/sopr-test-141`, really 1.3.0) + 100% save | done | claude | 2026-11-30 |
| B0a static trace (no local id_token check; NEX DataStore/Ranking over wss) | done | claude | 2026-11-30 |
| B0b IPC/ssl trace switches (5a9177e); boot trace | done | claude + W-B | 2026-11-30 |
| B0b trace run to Balloon World / rankings | pending | — | — |
| B1 DNS redirection (brief `~/sopr-wk/briefs/we-dns.md`) | running (W-E) | — | — |
| B2 TLS layer (1e96f3e) | done | claude + W-C | 2026-11-30 |
| B2 ssl service on tls.c (brief `wf-ssl.md`) | running (W-F) | — | — |
| B3 Nextendo account client, B4 acc id_token, B5 nifm/friends, B6 menu | pending | — | — |
| Live Balloon World test with the owner's account | blocked | — | — |

## Blockers
- Nextendo accepts only "1.4.1"; the owner's update is 1.3.0 → owner's 1.4.1 dump. Owner's Nextendo app client ID.

## Key Decisions
- SMOO co-op on smoo.it servers → `decisions/2026-11-30-smoo-it-servers.md`
- SMOO-Plus → SR-1.0.0 (0.6.0-pre stays) → `decisions/2026-11-30-smoo-plus-sr-1.0.0.md`
- Nextendo client for the updated game, own implementation → `decisions/2026-11-30-nextendo-client.md`
- SMOO-Plus port approach → `decisions/2026-11-29-smoo-plus-port.md`
