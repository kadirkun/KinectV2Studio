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
1. Contract C5.2 -- Given the worktree / When `test -f README.md && ls docs/*.md` / Then exit 0, lists 4 files. / Result: PASS
   `test -f README.md && ls docs/*.md` -> docs/export-formats.md docs/recording-format.md docs/troubleshooting.md docs/usage.md
2. Every flag documented -- Given both `--help` outputs / When each `--flag` token is grepped in docs/usage.md / Then none missing. / Result: PASS
   `--help` flags: --pipeline --screenshot --ply --frames --hover --depth-range --record --play (viewer), --format (kvs_export; also --help/-h in code).
   `grep -o -- '`--[a-z-]*' docs/usage.md | sort -u` -> --depth-range --format --frames --help --hover --pipeline --play --ply --record --screenshot (all 9 + --help).
3. Links resolve -- Given README.md and docs/*.md / When every relative markdown link target is checked / Then none missing. / Result: PASS
   `grep -o -- '](\([^)h][^)]*\)' README.md docs/*.md` -> 13 links, targets: ../README.md, recording-format.md, usage.md#kvs_export,
   export-formats.md#tum-rgb-d, export-formats.md#open3d-and-redwood, docs/{usage,recording-format,export-formats,troubleshooting}.md; all files exist;
   anchors match headings `## kvs_export`, `## TUM RGB-D`, `## Open3D and Redwood` (heading chosen so GitHub and GitLab slugs agree).
4. Commands run as written (spot check) -- Result: PASS
   - `./build/kvs_export --help` -> exit=0; `./build/kinect_viewer --help` -> exit=2 (as documented); `./build/kinect_viewer --play /nonexistent` -> `cannot play: /nonexistent is not a recording (no readable recording.json)`, exit=1.
   - Live sensor: `kinect_viewer --record recordings/desk --ply recordings/cloud.ply --frames 200` exit=0 (cloud.ply 2.7 MB);
     `kvs_export --format tum recordings/desk recordings/desk-tum` -> `exported 34 frames to recordings/desk-tum (tum)` exit=0, layout associations.txt depth/ depth.txt intrinsics.txt rgb/ rgb.txt, rows `789.508000 rgb/789.508000.png 789.508000 depth/789.508000.png`;
     `kvs_export --format open3d recordings/desk recordings/desk-open3d` -> exported 34 frames, exit=0, layout color/ depth/ intrinsic.json `{"width": 512, "height": 424, "intrinsic_matrix": [366.802185, 0, 0, 0, 366.802185, 0, 259.391907, 208.673904, 1]}`;
     `kinect_viewer --play recordings/desk --screenshot ... --frames 30` exit=0.
   - Full ctest: `100% tests passed out of 7`.
   - Note: these real recordings are in the worktree's gitignored `recordings/` (not committed); `rm` needed approval in the headless worker, so they were not deleted.
5. Troubleshooting covers the four topics -- Result: PASS
   `grep -c` in docs/troubleshooting.md: EGL 3, VA-API 4, usbfs_memory_mb 3, udev 3.

## Report
### Summary
Added `README.md` (what it is, quick start: hardware, NixOS module, `nix run`, dev build) and `docs/` with usage (every flag of both binaries), recording format v1, export formats and troubleshooting.
### Files Changed
- `README.md` -- new
- `docs/usage.md`, `docs/recording-format.md`, `docs/export-formats.md`, `docs/troubleshooting.md` -- new
### Challenges & Resolutions
- `kinect_viewer --help` is not a real flag (prints usage, exit 2) while `kvs_export --help` exits 0 -> documented as is; code unchanged (out of scope).
- Heading anchors: GitLab collapses `--` in slugs, GitHub doesn't -> headings without `/`, no anchor into README sections.
### Learnings
- none cross-cutting
