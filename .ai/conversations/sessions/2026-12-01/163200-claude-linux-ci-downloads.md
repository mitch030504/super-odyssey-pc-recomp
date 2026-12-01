# 2026-12-01 16:32 CET - claude (Opus 5.5, profile 4): Linux CI survives download / package-server outages

Owner: "why not fix the linux issue?" (the Linux CI job failing on GitHub's asset host, HTTP 618).

## Done
- W-AK (1470d21): tools/fetch.sh shared by build_deps.sh, package.sh, build_deps_macos.sh, build_deps_windows.sh,
  fetch_upscalers.sh, fetch_zig.sh - curl --retry 10 --retry-all-errors --retry-delay 60 (I raised it from 6x20 s: the
  618 spell lasted 20+ min), .part + pinned sha256, a mismatching file deleted; fetch_zig.sh no longer reuses a broken
  archive. CI caches: linux build/linux/src, macOS dmg build/deps/src archives. Local fake-server test 21/21 (I fixed the
  test's expected defaults after my change). CI 46667035373: Windows ok; 46667030301 macOS compile + DMG ok.
- CI Linux then failed on archive.ubuntu.com being unreachable from GitHub (apt-get update only warned; appimage.sh
  ignored the failed podman build inside $(...)).
- W-AK2 (d31ecfc): appimage.sh stops on a failed image build; Containerfile update+install retried ~10 min, an update
  with unfetched lists fails; image tagged by Containerfile sha256 (old tag kept for dev_quick.sh) and cached in CI
  (podman save/load). Stub tests 9/9 + 19/19 (re-run by me). CI 46671749074: retry ran 6 attempts, Ubuntu's archive was
  unreachable for all of them.
- W-AK3 (b4f5c87): amd64 apt sources via mirror+file (azure.archive.ubuntu.com, archive.ubuntu.com,
  mirrors.edge.kernel.org); arm64 unchanged. Real docker build here with archive/security.ubuntu.com -> 192.0.2.1:
  built, packages from azure/kernel.org, clang 21.1.8 / LLD 21 / Python 3.12.16 present; test image removed (its build
  cache layers stay in docker's cache).
- Fork line: cherry-picked as 6ebd4c0, 7c06633, c4c6572 (local only).

## Result
CI 46680244876 (b4f5c87): Linux + Windows green, caches saved. CI 46682278226: caches restored, image loaded,
no package servers or downloads touched, Linux 6.5 min instead of 9.5. Not in the upstream PRs; fork main not pushed.
