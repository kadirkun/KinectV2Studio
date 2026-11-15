# KVS-15 -- `--format open3d`: Redwood layout

## Spec
`kvs_export --format open3d IN_DIR OUT_DIR` writes the Open3D/Redwood RGB-D layout (what Open3D's reconstruction
system reads: a `color/` and a `depth/` folder, files paired by sorted name, plus a camera intrinsic JSON):
```
color/000000.jpg   512x424 registered colour, 8-bit BGR JPEG
depth/000000.png   512x424 16-bit undistorted depth in mm (depth_scale 1000), 0 = invalid
intrinsic.json     {"width": 512, "height": 424, "intrinsic_matrix": [fx,0,0, 0,fy,0, cx,cy,1]}  (column-major, IR camera)
```
Same rules as TUM: never overwrite (OUT_DIR missing or empty), bad recording -> PlaybackError (exit 1), validated
before OUT_DIR is created. No timestamp check (Redwood names by index, nothing can collide).
Contract C4.2 (owner KVS-15).

## Assumptions (checked)
- `RecordingReader::load` gives `registered` CV_8UC4 BGRX and `undistorted` CV_32FC1 mm -- src/recording_reader.h, used
  the same way by `exportTum` (KVS-14), which passes export_test.
- Registered colour and undistorted depth are aligned to the IR camera, so `intrinsic.json` uses the IR intrinsics --
  plan.md Technical Decisions + contract C4.2.
- Open3D `PinholeCameraIntrinsic` JSON = `width`, `height`, `intrinsic_matrix` (9 numbers, column-major) -- per the task
  line and Open3D's `PinholeCameraIntrinsic::ConvertToJsonValue`; Open3D's default depth_scale is 1000 (mm).
- No new dependency: JSON written by hand with `std::ofstream` (9 significant digits = exact float round trip).

## Proof Scenarios
1. Export layout -- Given: synthetic 5-frame recording / When: `exportOpen3d(rec, out)` / Then: returns 5;
   color/000000..000004.jpg (512x424 CV_8UC3, colour ≈ BGR 200,100,50 at principal point) and depth/000000..000004.png
   (512x424 CV_16UC1, value = 1000+i mm at principal point) / Result: PASS
   `nix develop --command bash -c 'cmake --build build && ctest --test-dir build -R export_test --output-on-failure -V'`
   (2026-11-15, exit 0): `5: export_test passed` -- the Open3D block asserts 5 color + 5 depth files, type/size,
   depth == 1000+i, colour within ±3.
2. intrinsic.json vs calibration.json (C4.2 check) -- Given: the export / When: parse `intrinsic.json` with
   cv::FileStorage and compare to `loadCalibration(rec/calibration.json)` / Then: width 512, height 424,
   intrinsic_matrix == [fx,0,0,0,fy,0,cx,cy,1] / Result: PASS
   `5: open3d intrinsic_matrix = [365.5 0 0 0 365.5 0 257.1 205.3 1]` (each value == calibration.json, as float)
3. Never overwrites + bad recording -- second export into the same dir throws ExportError; missing recording throws
   PlaybackError and creates nothing / Result: PASS
   `5: rejected as expected: .../open3d exists and is not an empty directory`; the `!exists(out4)` assert passed
4. CLI -- `kvs_export --format open3d REC OUT` exits 0 (export_test argv path); `--format open3d onlyone` exits 2;
   `--format open3d /nonexistent OUT` exits 1 with message (export_test_cli) / Result: PASS
   `5: exported 5 frames to .../open3d_cli (open3d)`; `6: export_cli_test passed`
5. C4.1/C4.2 contract check -- `nix develop --command ctest --test-dir build -R export_test --output-on-failure` exit 0 /
   Result: PASS -- `100% tests passed out of 2`; full suite `ctest --test-dir build`: `100% tests passed out of 6`

## Report
### Summary
Added `exportOpen3d` and `kvs_export --format open3d`: Redwood layout (color/NNNNNN.jpg registered colour,
depth/NNNNNN.png mm) plus Open3D `intrinsic.json` (column-major IR intrinsics). Contract C4.2 met as written.
### Files Changed
- `src/dataset_export.{h,cpp}` -- `exportOpen3d`
- `tools/kvs_export.cpp` -- `--format open3d`, usage text
- `tests/export_test.cpp` -- Open3D layout, depth mm, colour, intrinsic.json vs calibration.json, no-overwrite, bad input, CLI
- `tests/export_cli_test.sh` -- open3d exit codes 2/1 and message
### Challenges & Resolutions
- `-Wformat-truncation` on `%06zu` into a 16-byte buffer -> 24 bytes.
### Learnings
- cv::FileStorage reads plain hand-written JSON (the test uses it to parse intrinsic.json).
