// The app's version: the updater compares it with the newest release's tag (runtime/updater.c). Keep it the same as
// runtime/platform/windows.rc's FILEVERSION / ProductVersion (make dist checks). The 4th part is this fork's own:
// upstream's 1.2.0 plus the SMOO-Plus line.
#pragma once
#define APP_VERSION "1.2.0.2"

// Where updates come from: the GitHub repository ("owner/name") whose releases carry the Windows zip
// (make dist: "Super Odyssey PC Recomp SMOO-<version>-windows.zip"). This fork's own repository, not upstream's: the
// updater must not install an upstream build over this one. Empty: no update checks (the menu says so).
// ODYSSEY_UPDATE_REPO=<owner/name> overrides it (tests).
#define APP_UPDATE_REPO "mitch030504/super-odyssey-pc-recomp"
