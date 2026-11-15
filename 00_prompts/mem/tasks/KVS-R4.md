# KVS-R4 -- Phase Review: Dataset Export

Run 2026-11-15 17:21-17:40 in the phase 4 worktree. Logs, the live recording and both exports are in ROOT
`00_prompts/mem/logs/KVS-R4-*` (gitignored: they show the user's home; not committed). The review-only check program
is `ROOT/00_prompts/mem/logs/KVS-R4-check/{check.cpp,run.sh}` (links `build/librecording_reader.a`).

## Build + full suite
Fresh configure in a new dir: `nix develop --command bash -c 'cmake -S . -B build-review -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build-review && ctest --test-dir build-review --output-on-failure'`
-> exit 0, `grep -c warning:` -> 0, `100% tests passed out of 6` (frame_convert, calibration, recorder, playback, export_test, export_test_cli).

## Contract
- requires C2.1 / C2.3 -- PASS: `ctest --test-dir build -R 'calibration_test|recorder_test'` both Passed.
- C4.1 / C4.2 check -- PASS: `nix develop --command ctest --test-dir build -R export_test --output-on-failure` -> `100% tests passed out of 2`.
- `git diff main -- 00_prompts/mem/contracts.md` empty: no provides line changed, no deviations.

## KVS-14 -- TUM export -- PASS
Proof scenarios re-run (`ctest --test-dir build -R 'export_test|playback_test' -V`):
1. Reader refactor keeps playback -- PASS: `playback_test passed`.
2. TUM layout -- PASS: `export_test passed` (5 rgb/depth files, index files, intrinsics.txt asserted).
3. Depth scaling -- PASS: `5: depth[205,257] frame 0 = 5000`.
4. Registered colour -- PASS (asserted in export_test).
5. No overwrite / bad input -- PASS: `rejected as expected: .../tum exists and is not an empty directory`,
   `... missing is not a recording (no readable recording.json)`, `... timestamps not strictly increasing at row 1`.
6. CLI exit codes -- PASS: `export_cli_test passed`; `exported 5 frames to .../tum_cli (tum)`; `kvs_export --help` -> exit 0.
7. C4.1 check -- PASS (above).

## KVS-15 -- Open3D/Redwood export -- PASS
1. Export layout -- PASS: `export_test passed` (Open3D block: 5 color + 5 depth, type/size, depth == 1000+i, colour ±3).
2. intrinsic.json vs calibration.json (C4.2) -- PASS: `5: open3d intrinsic_matrix = [365.5 0 0 0 365.5 0 257.1 205.3 1]`.
3. No overwrite + bad recording -- PASS: `rejected as expected: .../open3d exists and is not an empty directory`.
4. CLI -- PASS: `5: exported 5 frames to .../open3d_cli (open3d)`; `6: export_cli_test passed`.
5. C4.1/C4.2 check -- PASS (above).

## KVS-16 -- dataset-export spec -- PASS
`mem/specs/dataset-export.md` exists, is in the memory.md Spec Index, and matches the real outputs below: TUM index files
have 3 header comment lines, intrinsics.txt 2 comment lines + `512 424 fx fy cx cy`, Open3D `color/000000.jpg`,
intrinsic.json shape, exit codes 0/1/2, `--help` exit 0, usage text.

## Phase checks (task line)
1. Real 5 s recording (sensor present: `lsusb` -> `045e:02c4 Xbox NUI Sensor`, no other process using it) -- PASS:
   `timeout 60 ./build/kinect_viewer --record <ROOT>/00_prompts/mem/logs/KVS-R4-rec5s --screenshot …/KVS-R4-rec.png --frames 800`
   -> exit 0, `recording finished: …/KVS-R4-rec5s (71 frames, 0 dropped)`, pipeline cl, serial 044154341047;
   timestamps 716337..721004 ms (4.7 s); colour/depth/ir 71 files each, frames.csv 72 lines.
2. Export both formats (`ROOT/00_prompts/mem/logs/KVS-R4-export.sh`) -- PASS:
   `exported 71 frames to …/KVS-R4-tum (tum)` exit 0; `exported 71 frames to …/KVS-R4-open3d (open3d)` exit 0.
3. Frame counts match the recording (71) -- PASS: `tum rgb=71 depth=71 assoc=71 rgb.txt=71 depth.txt=71`, `open3d color=71 depth=71`.
4. TUM depth = recording mm × 5 at sampled pixels -- PASS (`KVS-R4-check/run.sh`, exit 0):
   `sampled 72633 px (59657 valid): TUM != round(undistorted*5): 0, Open3D != round(undistorted): 0`
   (every 13th row × 17th column of all 71 frames; undistorted = recording depth recomputed from calibration.json, see
   dataset-export.md). At the principal point: `raw depth png=4226 mm, undistorted=4226.0 mm, TUM=21130 (=x5.000), Open3D=4226`.
   Against the raw distorted depth png: `TUM within 2% of raw recorded mm*5: 55177/56254` -- the rest are pixels moved by undistortion (by design).
5. Timestamps strictly increasing -- PASS: `associations rows=71 recording frames=71 timestamp violations=0 first=716.337000 last=721.004000`
   (each = frames.csv timestamp_ms / 1000, rgb time == depth time).
6. Open3D intrinsic matrix = calibration fx, fy, cx, cy -- PASS: calibration.json ir `fx 366.80218505859375, fy 366.80218505859375,
   cx 259.39190673828125, cy 208.67390441894531`; intrinsic.json `[366.802185, 0, 0, 0, 366.802185, 0, 259.391907, 208.673904, 1]`
   (9 significant digits, column-major); TUM intrinsics.txt `512 424 366.802185 366.802185 259.391907 208.673904`.
7. Bad input dir exits non-zero with a message -- PASS: `--format tum /nonexistent OUT` and `--format open3d /nonexistent OUT` ->
   `kvs_export: /nonexistent is not a recording (no readable recording.json)`, exit 1, OUT not created; one positional -> usage, exit 2.

## Verdict
All pass. Merging phase 4.
