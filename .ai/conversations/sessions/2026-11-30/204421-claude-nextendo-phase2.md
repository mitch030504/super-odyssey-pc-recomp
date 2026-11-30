---
agent: claude (Claude Opus 5.5, Claude Code; orchestrating opencode deepseek-v4.1-flash workers)
started: 2026-11-30 ~19:40 CET
ended: 2026-11-30 20:46 CET
task: continue docs/NEXTENDO.md phase 2 (B1, B2, B3 part 1, B4, import of control.nacp) + SMOO-Plus A6 + smoo.it live
tags: [#feature, #test, #bugfix, #docs, #investigation]
---

## Summary
Owner picked the worker model (`opencode-go/deepseek-v4.1-flash#max`) and OK'd one smoo.it live session. Five worker
tasks (W-E DNS, W-F ssl, W-G https+catalog, W-I acc id_token, W-J control.nacp) reviewed hunk by hunk, merged,
re-tested, committed locally. Found that last session's SR client crashed right after connecting (mod bug on a first
boot without a save); with saves, two SR clients play together on the local server and one joined a public smoo.it
server. B0b (Balloon World trace) blocked on scripted input on 1.4.1; the owner played it by hand at the end.

## Commits (branch smoo-plus, local only)
f2953d7 docs · 9be747f B1 DNS · 7e09751 B2 ssl · 17790f1 SR doc · fdd4bd5 B4 id_token · 0e9405f B3 part 1 ·
52641f0 control.nacp import. Uncommitted at handoff: docs/NEXTENDO.md + .ai/ (this write-back; committed next).

## Review fixes (Claude)
- ssl.c: W-F's weak stand-ins (incl. a weak `g_rt_unwind`) moved to `tests/ssl_trace_stubs.c` (runtime can't link fakes).
- nxpkg.c: the Control NCA carries the base program id even in an update (worker matched only the update title).
- Monocypher 4.0.2: re-downloaded and compared by Claude (SHA-512 + byte-identical files).

## Tests run
test-dns-redirect 58 (+57 env), test-ssl-service 58, test-ssl-trace 30, test-ssl 44, test-bsd 78, test-acc-idtoken 130,
test-nextendo-catalog 62, test-nacp, test-settings-player-name; app builds (no new warnings). Game runs: SR A/B
(runs 3-6; run 6 = both together, puppets + name tags + debug menu player pages, no crash), smoo.it live 3 min
(schwegelbin.smoo.it:1027, Socket Connected, 1/8, no errors), `--extract-control-nacp` on the real packages (update
1.3.0, base 1.0.0).

## Issues / findings
- SR-1.0.0 first boot without a save: SIGSEGV reading NULL from GameDataFunction::getNextStageName in the mod's
  SpeedbootLoad::getStageName (docs/SMOO-PLUS-PORT.md "SR-1.0.0"). Give SR data roots a save.
- A fresh data root's shader preparation ignored the first SIGTERM; my run-4 script lost its `&` (sequential runs) -
  both cost reruns.
- ODYSSEY_INPUT never reaches the 1.4.1 notification pages; ODYSSEY_DUMP_PAD crashes on 1.4.1 (1.0.0 offsets).
- Wrote the default data folder `~/.local/share/super-odyssey-pc-recomp/` by running a dev switch without
  ODYSSEY_DATA_ROOT (only our log in it; removed). Owner's `power-moon-recomp` untouched.
- B2 limit: blocking guest sockets block inside mbedTLS (reboot can't end it).

## Next
docs/NEXTENDO.md "Running / next": W-H review/merge; nextendo_startup() wiring + B6 menu; read the owner's B0b trace;
scripted input on 1.4.1; owner: Nextendo client ID + real 1.4.1 dump.

## References
docs/NEXTENDO.md, docs/SMOO-PLUS-PORT.md, ~/sopr-wk/briefs/{we-dns,wf-ssl,wg-catalog,wh-account,wi-idtoken,wj-nacp}.md,
.refs/nextendo-dl/{integration-guide.js,developers-docs.js}, api.smoo.it/servers.json, monocypher.org/download.
