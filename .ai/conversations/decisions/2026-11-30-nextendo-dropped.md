# Decision: Nextendo Network support dropped; SMOO-Plus only (2026-11-30)

**Decided by:** the owner, 2026-11-30 ~21:00 CET ("we can drop nextendo support and focus fully on smoo"; then
"Remove it" for the code already committed).
**Supersedes:** `2026-11-30-nextendo-client.md`.

## What was removed
One commit reverts the six Nextendo commits on `smoo-plus`: 1e96f3e (TLS layer + vendored Mbed TLS 3.6.8, pinned
roots in `data/nextendo/`), 9be747f (B1 DNS redirection, the `nextendo` setting), 7e09751 (B2 real `ssl` service,
`bsd_host_socket_take/put`), fdd4bd5 (B4 `acc` id_token), 0e9405f (B3 part 1 `https.c` + Monocypher catalog check),
52641f0 (import keeps `control.nacp`, `--extract-control-nacp`). docs/NEXTENDO.md deleted; its SMOO-Plus findings moved
to docs/SMOO-PLUS-PORT.md "SR-1.0.0".

## What stayed
5a9177e: `ODYSSEY_TRACE_IPC` and the `ssl` trace stub (`ODYSSEY_SSL_TRACE`), generic dev switches. The worker clones
under `~/sopr-wk/` (wh-account = the unmerged account client, wk-menu) and the 1.4.1 test copy `~/sopr-test-141` are
left on disk (not part of the repo); the history keeps the removed code if it is ever wanted again.

## Now
SMOO-Plus SR-1.0.0 on game 1.0.0: first-boot crash, checkpoint / regional-coin sync test, play-test polish, release
readiness (owner's picks, all four).
