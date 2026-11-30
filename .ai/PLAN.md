# Current Plan

## Active Work
**Nextendo Network client + SMOO-Plus SR-1.0.0** (branch `smoo-plus`): phase 1 done; phase 2 in progress (2026-11-30).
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
| A6 two SR clients + mod menu (local server), smoo.it live once | done | claude | 2026-11-30 |
| A6 checkpoint / regional-coin sync | pending (needs a scripted route) | — | — |
| B-prep 1.4.1 test copy (`~/sopr-test-141`, really 1.3.0) + 100% save | done | claude | 2026-11-30 |
| B0a static trace (no local id_token check; NEX DataStore/Ranking over wss) | done | claude | 2026-11-30 |
| B0b IPC/ssl trace switches (5a9177e); boot trace | done | claude + W-B | 2026-11-30 |
| B0b trace run to Balloon World / rankings | owner playing it by hand (scripted input fails on 1.4.1) | owner + claude | 2026-11-30 |
| B1 DNS redirection (9be747f) | done | claude + W-E | 2026-11-30 |
| B2 TLS layer (1e96f3e) | done | claude + W-C | 2026-11-30 |
| B2 ssl service on tls.c (7e09751) | done | claude + W-F | 2026-11-30 |
| B3 part 1 https + signed catalog (0e9405f) | done | claude + W-G | 2026-11-30 |
| B3 part 2 account client `nextendo.c` (W-H) | running at handoff | W-H | 2026-11-30 |
| B4 acc id_token (fdd4bd5) + import keeps control.nacp (52641f0) | done | claude + W-I/W-J | 2026-11-30 |
| Wire nextendo_startup(); B5 nifm/friends; B6 menu | pending | — | — |
| Live Balloon World test with the owner's account | blocked | — | — |

## Blockers
- Nextendo accepts only "1.4.1"; the owner's update is 1.3.0 → owner's 1.4.1 dump. Owner's Nextendo app client ID.
- Scripted input doesn't reach the 1.4.1 Update Notifications screen (test-tool gap).

## Key Decisions
- SMOO co-op on smoo.it servers → `decisions/2026-11-30-smoo-it-servers.md`
- SMOO-Plus → SR-1.0.0 (0.6.0-pre stays) → `decisions/2026-11-30-smoo-plus-sr-1.0.0.md`
- Nextendo client for the updated game, own implementation → `decisions/2026-11-30-nextendo-client.md`
- SMOO-Plus port approach → `decisions/2026-11-29-smoo-plus-port.md`
