# KVS-R5 -- Phase Review: Docs & Packaging

Reviewed at 7b595de (2026-11-15). Sensor connected (serial 044154341047).

## Full suite
- `nix develop --command bash -c 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build && ctest --test-dir build --output-on-failure'` (worktree) -> exit 0, `100% tests passed out of 7` (frame_convert, calibration, recorder, playback, point_cloud, export, export_test_cli).
- Same command in a fresh `git clone` of the phase branch (README "Development build", as written) -> exit 0, `100% tests passed out of 7`.

## KVS-17 -- Flake package + app: PASS
1. C5.1 from a clean checkout -- `git clone --branch docs/readme-and-packaging <worktree> logs/KVS-R5-clean` (HEAD 7b595de), `nix build <clean>#kinect-viewer -L` -> exit 0, built from source in the log (`stripping ... kinect-viewer-0.1.0/bin`); `test -x .../bin/kinect_viewer && test -x .../bin/kvs_export` -> `C5.1_OK`; `bin/` = kinect_viewer, kvs_export. PASS
2. C5.1 check verbatim in the worktree -- `nix build .#kinect-viewer && test -x result/bin/kinect_viewer && test -x result/bin/kvs_export` -> `C5.1_CHECK_OK`. PASS
3. `nix run . -- --help` -> prints `usage: kinect_viewer [--pipeline cpu|gl|cl|cuda] [--screenshot FILE.png] [--ply FILE.ply] [--frames N] [--hover X Y] [--depth-range MIN MAX] [--record DIR | --play DIR]` plus one line per flag. PASS
4. Packaged kvs_export -- `nix develop --command sh tests/export_cli_test.sh result/bin/kvs_export` -> `export_cli_test passed`. PASS
5. Existing outputs -- `nix flake check --no-build` -> `all checks passed!`. PASS
6. Dev build unaffected -- see Full suite. PASS

## KVS-18 -- README.md and docs/: PASS
1. C5.2 -- `test -f README.md && ls docs/*.md` -> export-formats.md recording-format.md troubleshooting.md usage.md, `C5.2_OK`. PASS
2. Every `--help` flag documented -- viewer flags --pipeline --screenshot --ply --frames --hover --depth-range --record --play, kvs_export --format; `grep -o -- '`--[a-z-]*' docs/usage.md | sort -u` lists all 9 plus `--help`. PASS
3. Links resolve -- `grep -o -- '](\([^)h][^)]*\)' README.md docs/*.md` -> 13 relative links; all target files exist; anchors `#tum-rgb-d`, `#open3d-and-redwood`, `#kvs_export` match headings `## TUM RGB-D`, `## Open3D and Redwood`, `## kvs_export`. PASS
4. Commands run as written (in the clean clone, live sensor) -- PASS
   - README: dev build command (above); `nix run . -- --help` (above); `nix build .#kinect-viewer` (above).
   - usage.md `--record recordings/desk` (stopped with `timeout 40`) -> 576 rows in frames.csv, all files present. `frames` in recording.json stays 0 because the process was killed: exactly what recording-format.md says about that case.
   - usage.md `--play recordings/desk` -> runs, loops (killed by timeout); with `--screenshot --frames 60`, `screenshot written`. The screenshot shows Playback, `Frame: 21 / 576`, all four panels and the 3D cloud. It contains the user's home and stays only in uncommitted logs/.
   - usage.md `--ply recordings/cloud.ply --frames 200` -> exit 0, `ply written: recordings/cloud.ply (182572 points)`, header `format binary_little_endian 1.0`, `element vertex 182572`.
   - usage.md `--pipeline cpu --depth-range 0.5 2` -> runs on `CpuDepthPacketProcessor ~14 Hz`.
   - usage.md: running `--record recordings/desk` again -> exit non-zero, `cannot record: recordings/desk already holds a recording`, so it is never overwritten, as documented. `kinect_viewer --help` exits non-zero (documented as 2); `kvs_export --help` exits 0.
   - usage.md kvs_export examples -> `exported 576 frames to recordings/desk-tum (tum)`, `exported 576 frames to recordings/desk-open3d (open3d)`. Layouts match export-formats.md. intrinsic.json `[366.802185, 0, 0, 0, 366.802185, 0, 259.391907, 208.673904, 1]`; rgb.txt has 3 comment lines, then `793.077000 rgb/793.077000.png`.
   - troubleshooting.md: `nix develop --command lsusb -d 045e:` -> `045e:02c4 Microsoft Corp. Xbox NUI Sensor`. `env LIBVA_DRIVER_NAME=bogus Protonect cpu -frames 100` -> exit 0; `Protonect cl` (with `-frames 100` added, to stop it) -> exit 0. `nix develop --command ldd --version` -> `ldd (GNU libc) 2.44`. The rules file `lib/udev/rules.d/90-kinect2.rules` exists in the libfreenect2 package. NixOS module options `enable`, `package`, `usbfsMemoryMB` and `group` exist in flake.nix (lines 289-308).
   - Not run, because the session doesn't allow them; none of them is project code: host `ldd --version`, `cat /sys/module/usbcore/parameters/usbfs_memory_mb`, `nix flake update nixpkgs` (it would rewrite flake.lock), `sudo udevadm ...`, and the Python open3d snippet (Open3D isn't installed). They are standard tool invocations.
5. Troubleshooting covers glibc/EGL, VA-API, usbfs + USB 3 and udev: there is one section per topic (`grep -n "^## " docs/troubleshooting.md`). PASS

## Verdict
All pass: merge.
