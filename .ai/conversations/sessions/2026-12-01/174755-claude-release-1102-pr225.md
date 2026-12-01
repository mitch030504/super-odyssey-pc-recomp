# claude (Opus 5.5, profile 4): release 1.1.0.2 and upstream PR #225

Owner: "1. go ahead. 2. go ahead." (1 = upstream PR with the CI fixes, 2 = push fork main + release 1.1.0.2).

## Release 1.1.0.2
- 36f2e2a: version.h / windows.rc / configure.rc 1.1.0.2 + README fork section (1.1.0.2, the switch, macOS DMG, not
  played on a Mac). README is packaged (AppImage, DMG), so the first CI run was cancelled and rebuilt with it.
- CI on ci/release-1.1.0.2: build 46689731168 (Linux, Windows), macos-build 46689728642 (compile-check incl.
  test-mac-native, DMG). Downloaded to ~/sopr-test-rel2/dl.
- Smoke tests: Windows zip (~/sopr-test-win/app10) under Proton-GE on root2 via win_reboot.sh: connect, Cap Kingdom,
  reboot at 2000, reconnect; screenshot OK. AppImage on ~/sopr-test-srf: settings online=1 (as 1.1.0.1 wrote it): mod,
  rtld 0x6fff000000, connect, restart, reconnect, screenshots OK; online=0: vanilla library, "needs Online multiplayer"
  message, no connection, title screen (Online+ logo: the mod's romfs still applies, as documented).
- Release notes corrected before publishing: 1.1.0.1 already had the `online` key ("Online" toggle) - on stays on.
- fork main 43a1f17..36f2e2a (fast-forward); gh release create v1.1.0.2 (first try failed: short sha as target -> 422,
  nothing created); assets zip, AppImage, DMG. Latest = v1.1.0.2. Updater: 1.1.0.1 AppImage reports "newest release
  v1.1.0.2 (this is 1.1.0.1)"; 1.1.0.2 "(this is 1.1.0.2)". ci/release-1.1.0.2 deleted.

## PR #225
- ~/sopr-wk/prci branch pr-ci-downloads on upstream main cba384d: the three CI commits re-made without fork run numbers
  (comment + messages); code identical otherwise. CI: 46689555719 Linux/Windows green; macOS 46689554709 cancelled
  (never got a runner while the release's macOS run held one), re-run 46694319157 green.
- gh pr create -> #225 (first call's output hidden by my tail; second call said it exists).

## Local state
smoo-plus = fork/main 36f2e2a + this handoff commit (not pushed).
