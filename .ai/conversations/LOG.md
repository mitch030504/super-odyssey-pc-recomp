# Activity Log (append-only)

Tags: #question #bugfix #feature #refactor #spec #plan #review #decision #migration #config #test #docs #deploy #setup

---
## 2026-11-30 16:15 — claude #feature #plan #docs #setup
**Task:** Port SMOO-Plus (online multiplayer mod) into the recomp; then assess "latest SMOO-Plus commit" and Nextendo
compatibility; write the handoff (catch-up entry for the session of 2026-11-29/30, times before 16:15 not recorded).
**Outcome:** SMOO-Plus 0.6.0-pre runs as a lifted 4th module on game 1.0.0 (Linux): two recomp clients see each other,
ImGui menu draws, Online/Player name menu, `make codemod` dev build. Commits 625047c..c8082b4, handoff 4851411.
Feasibility done; owner approved docs/NEXTENDO.md (Nextendo client on 1.4.1 + SMOO-Plus SR-1.0.0). .ai/ bootstrapped.
**Files:** see sessions/2026-11-30/161519-claude-smoo-plus-and-nextendo-plan.md
**Next:** docs/NEXTENDO.md B0 trace spike (needs a 1.4.1 test copy) + A1-A2 (SR-1.0.0 manifest); owner registers the Nextendo app.
---

## 2026-11-30 18:03 CET — Claude (Opus 5.5), aisw profile 4 setup
Set up aisw Claude profile 4 (~/.aisw/profiles/claude/4) to share plugins and skills with the other profiles. No project files changed.
---

## 2026-11-30 20:46 CET — claude (Opus 5.5, orchestrating opencode) #feature #test #bugfix #docs
**Task:** continue NEXTENDO phase 2 + SMOO-Plus A6 + one smoo.it live session (owner OK'd).
**Outcome:** 7 local commits (f2953d7..52641f0): B1 DNS, B2 ssl, B3 part 1 (https + signed catalog), B4 id_token,
control.nacp import (update = 1.3.0). Two SR clients see each other; smoo.it live 3 min OK. SR-1.0.0 crashes on a
first boot without a save (mod bug). B0b blocked on scripted input on 1.4.1; owner played it by hand. W-H running.
**Files:** sessions/2026-11-30/204421-claude-nextendo-phase2.md
**Next:** review/merge W-H; wire nextendo_startup + B6 menu; read the owner's B0b trace log.
---
## 2026-11-30 21:35 CET — claude (Claude Opus 5.5) — Nextendo removed; SMOO SR-1.0.0 fixes and tests
Owner dropped Nextendo ("Remove it"): 491d1be reverts B1-B4 + TLS/https/catalog/nacp. SR first-boot crash fixed
(626bec2, gen.py module-relative wrapper + smoo_fixes.c); checkpoint sync verified (1c63196, tools/smoo/sync_test.sh);
six-kingdom tour OK (be74558); 1.4.1 input gap was zsh `:A`. W-L (gamebuild of the mod's library) running via MCP.
**Files:** sessions/2026-11-30/213119-claude-nextendo-removed-smoo-sr.md, decisions/2026-11-30-nextendo-dropped.md
**Next:** review/merge W-L, real player-build test; regional coins; Windows/macOS code mods.
---
