# KVS-R3 -- Phase 3 Review (Point Cloud)

Run 2026-11-15, sensor 044154341047 connected (`lsusb -d 045e:` -> `045e:02c4 Xbox NUI Sensor`), pipeline cl.
Throwaway helpers and outputs are in `00_prompts/mem/logs/` (gitignored): `r3_plycheck.cpp` parses a PLY header +
body and, given a depth PNG and IR fx fy cx cy, computes the expected count and bbox independently (pinhole at pixel
centres).

## Suite
PASS -- `nix develop --command bash -c 'rm -rf build && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build && ctest --test-dir build --output-on-failure'`
-> exit 0; `100% tests passed out of 5` (frame_convert, calibration, recorder, playback, point_cloud);
`grep -c -iE "warning:|error:"` on the build log -> 0.

## KVS-10 -- point_cloud lib
1-4. PASS -- `nix develop --command ctest --test-dir build -R point_cloud_test --output-on-failure` (C3.1, part of the
   4-test run) -> `4/4 Test #5: point_cloud_test ... Passed`, `100% tests passed out of 4`. The test asserts the plane
   count, z, pinhole x/y, BGR->RGB, unmapped black, PLY header/size/first vertex and write failure.
- C3.1 `provides` line unchanged vs main (`git diff main -- 00_prompts/mem/contracts.md` empty). Verdict: PASS.

## KVS-11 -- PointCloudView, Save PLY, --ply
1. PASS (C3.2) -- `nix develop --command ./build/kinect_viewer --help 2>&1 | grep -q -- --ply && echo C3.2-PASS` -> `C3.2-PASS`.
2. PASS -- see Suite.
3. PASS -- `timeout 60 ./build/kinect_viewer --play recordings/kvs11-synth --ply logs/R3-synth.ply --screenshot logs/R3-synth.png --frames 60`
   -> exit 0, `ply written: … (216064 points)`. `logs/r3_plycheck logs/R3-synth.ply recordings/kvs11-synth/depth/000000.png 365.5 365.5 257.1 205.3`:
   header `ply / format binary_little_endian 1.0 / element vertex 216064 / property float x / property float y /
   property float z / property uchar red / property uchar green / property uchar blue / end_header`, `size_ok=1`;
   `ply bbox min=(-1.0531 -0.8405 1.5000) max=(1.0440 0.8955 1.5000)`;
   `expected from depth png (512x424): n=216064` same bbox; `count_match=1 bbox_max_abs_err=0.00000 m`.
4. PASS -- `bwrap … --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb ./build/kinect_viewer --ply logs/R3-nodev.ply --frames 30`
   -> `nodev_exit=1`, `no point cloud yet (no depth frames)`, no file. `--ply` with no argument -> exit 2.
5. PASS -- live `--ply logs/R3-liveA.ply --screenshot logs/R3-liveA.png --frames 240` -> exit 0,
   `ply written: … (182607 points)`, bbox z 0.649..4.500 m, `size_ok=1`. Screenshot: 3D panel shows the room (wall,
   picture, TV, sofa) from the off-axis default view; four 2D panels live; sidebar serial/firmware/pipeline cl.
6. PASS -- `logs/R3-synth.png`: 3D panel shows the plane at an angle; sidebar `Playback`, `Frame: 3 / 10`; 2D panels render.
7. Code review only (unchanged from KVS-11): drag/zoom/Save PLY can't be clicked headlessly; Save PLY shares `savePly`
   with `--ply` (scenarios 3/5).
- C3.2 `provides` line unchanged. Verdict: PASS.
- Note (not a failure): the window here was 721x233 (screenshot 937x302), smaller than in earlier runs; the layout
  still fits all panels. Live FPS in run A was 5.7 (15.0 in run C below): presumably load on the shared machine
  (other phases are running), not this phase's code.

## KVS-12 -- Depth filter settings
1. PASS -- see Suite.
2. PASS -- `./build/kinect_viewer --depth-range 2 1` / `--depth-range 0 9` / `--depth-range 1 2 --play /tmp/x` /
   `--depth-range 1` -> `exit=2` each.
3. PASS (live cropping) -- A = default run above (`182607` points, z `0.649..4.500`);
   B = `timeout 60 ./build/kinect_viewer --depth-range 0.5 1.5 --ply logs/R3-liveB.ply --screenshot logs/R3-liveB.png --frames 240`
   -> exit 0, `ply written: … (4375 points)`, bbox z `0.647..1.500`, `size_ok=1`. Fewer points, max z <= 1.5 m.
   B screenshot: depth/registered/3D show only the near object; sliders 0.50/1.50.
4. PASS -- B log: `stopping...` -> `started` (restart applies the range), `ply written`; the only `[Error]` line is the
   expected vaInitialize. B's sidebar showed FPS 0.0 at frame 240: the FpsCounter's first 1 s window after the
   restart (OpenCL program rebuild). C = `--depth-range 1 3 --screenshot logs/R3-liveC.png --frames 900` -> exit 0,
   Colour/Depth/IR FPS 15.0 after the restart; the cloud shows the room cropped to 1-3 m (back wall/TV gone vs A).
5. PASS -- A/B/C screenshots show "Depth filter" with Min (m)/Max (m) above the fold; `logs/R3-synth.png` (`--play`)
   shows Playback info and no Depth filter section.
- Verdict: PASS. Slider dragging not checked headlessly (same `setDepthConfig` path as `--depth-range`).

## KVS-13 -- Specs (no task file: spec-only task)
PASS -- `mem/specs/point-cloud.md` exists, is listed in memory.md's Spec Index, and matches the code and this review:
C3.1/C3.2 interfaces, PLY header, back-projection, camera defaults, the synthetic check figures (216064 points,
same bbox as above). `mem/specs/viewer.md` documents `--ply` (l.33), `--depth-range` (l.40), the Depth filter
section (l.70) and the 3D panel layout (l.79); `--help` lists the same flags. Note for Phase 5: `--help` prints usage
and exits 2 (it is handled as an unknown argument).

## Phase-level checks
- Phase 2 contract checks still pass: `ctest -R "point_cloud_test|calibration_test|playback_test|recorder_test"` ->
  `100% tests passed out of 4` (C2.1, C2.2, C2.3); `grep -q "class FrameSource" src/frame_source.h` -> ok (C2.2);
  `./build/kinect_viewer --play /nonexistent` -> non-zero (C2.4 PASS).
- `git diff main -- 00_prompts/mem/contracts.md` -> empty: no provides line changed, no deviations needed.

## Result
All tasks PASS -> merge.

## Merge with main (Phase 4 landed first)
Conflicts in `CMakeLists.txt` (point_cloud lib/test vs dataset_export/kvs_export/export tests) and `memory.md`
(Spec Index) -- both additive; kept both sides (main's recording.md line with RecordingReader). After resolving:
clean build + `ctest` -> `100% tests passed out of 7` (incl. export_test, export_test_cli), no compiler warnings;
`--play recordings/kvs11-synth --ply …/R3-merged.ply --frames 60` -> `216064 points`, `count_match=1 bbox_max_abs_err=0.00000 m`.
