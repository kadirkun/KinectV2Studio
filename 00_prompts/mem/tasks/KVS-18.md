# KVS-18 -- README.md and docs/

## Spec
- `README.md`: what it is; quick start without screenshots: hardware (Kinect v2 + adapter, USB 3), NixOS module, `nix run`, dev build.
- `docs/`: `usage.md` (both binaries, every `--help` flag), `recording-format.md` (v1), `export-formats.md` (TUM, Open3D/Redwood),
  `troubleshooting.md` (glibc mismatch / EGL, VA-API on NVIDIA, usbfs memory + USB 3, udev permissions).
- Docs describe current code; sources: `mem/specs/*.md`, `--help` output, `flake.nix`, KVS-01 task notes (glibc/EGL).
- No screenshots, no real recordings committed.

## Assumptions (checked)
- `kinect_viewer --help` is not a recognised flag: it prints usage and exits 2 (ran it: `exit=2`). `kvs_export --help` exits 0. Docs say so; not changing code here.
- Flags in `kinect_viewer --help`: --pipeline --screenshot --ply --frames --hover --depth-range --record --play (ran `--help`).
- Flags in `kvs_export --help`: --format, IN_DIR, OUT_DIR (ran `--help`).
- The NixOS module is `nixosModules.kinectv2` with options `hardware.kinectv2.{enable,package,usbfsMemoryMB,group}` (flake.nix).
- `nix run .` runs `kinect_viewer` (apps.default, KVS-17); `nix build .#kinect-viewer` gives both binaries (KVS-17 evidence).
- glibc/EGL failure: dev shell glibc older than host GL driver -> `GLFW error 65542 EGL: Failed to get EGL display`; fix by updating the flake's nixpkgs (KVS-01 notes).

## Proof Scenarios
1. Contract C5.2 -- Given the worktree / When `test -f README.md && ls docs/*.md` / Then exit 0, lists 4 files.
2. Every flag documented -- Given both `--help` outputs / When each `--flag` token is grepped in docs/usage.md / Then none missing.
3. Links resolve -- Given README.md and docs/*.md / When every relative markdown link target is checked with `test -e` / Then none missing.
4. Commands run as written (spot check) -- `nix develop --command ./build/kvs_export --help` exit 0; `nix develop --command ./build/kinect_viewer --play /nonexistent` exit 1 with `cannot play:`; the export example on a synthetic recording (from export_test) produces the documented layout.
5. Troubleshooting covers the four topics -- grep docs/troubleshooting.md for `EGL`, `VA-API`, `usbfs_memory_mb`, `udev`.
