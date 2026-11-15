# KVS-14 -- kvs_export CLI, TUM RGB-D format

## Spec
`kvs_export --format tum IN_DIR OUT_DIR` converts a recording (format v1) into a TUM RGB-D dataset:
- `rgb/<t>.png` registered colour 512x424 BGR (0 = unmapped), `depth/<t>.png` undistorted depth, 16-bit, mm × 5
  (TUM factor 5000 per metre); `<t>` = timestamp in seconds, 6 decimals (`timestamp_ms / 1000`, sensor clock).
  Depth is the *undistorted* depth: that is the image the registered colour and the IR pinhole intrinsics belong to.
- `rgb.txt`, `depth.txt` (TUM header comments + `t path`), `associations.txt` (`t rgb/t.png t depth/t.png`).
- `intrinsics.txt`: `width height fx fy cx cy` of the IR camera (TUM has no standard file for this).
- Exit codes: 0 ok; 2 + usage on bad args (missing/unknown format, wrong positional count); 1 + message on
  unreadable input, non-empty OUT_DIR (never overwrites) or non-increasing timestamps (file names would collide).
- `--help`: usage on stdout, exit 0. `--format open3d` belongs to KVS-15 (until then: exit 2, unknown format).

Design: the recording parser + per-frame decode/registration in `RecordingPlayer` moves into a synchronous
`RecordingReader` (`src/recording_reader.{h,cpp}`), used by both the player and the exporter — no duplicate parser.

## Assumptions (checked)
- `Registration::apply` recomputes undistorted + registered from raw depth + colour (recording_player.cpp:103-117,
  playback_test asserts it) -> reuse, not reimplement.
- C4.1 check is `ctest -R export_test`: a regex, so `export_test` and `export_test_cli` both run under it.
- Recorder writes timestamps from `FrameSet::timestampMs` (recording.md); test can set them freely.

## Proof Scenarios
All run 2026-11-15 ~17:13 in this iteration, after the final code change (build had no warnings).

1. Reader refactor keeps playback -- Given: RecordingPlayer now built on RecordingReader / When: `ctest -R playback_test` / Then: passes unchanged / Result: PASS
   `nix develop --command ctest --test-dir build -R playback_test` -> `100% tests passed out of 1`
2. TUM layout -- Given: synthetic 5-frame recording (ts 5000+100i ms, depth 1000+i mm) / When: exportTum / Then: 5 files in rgb/ and depth/, rgb.txt/depth.txt/associations.txt each with 5 data lines in increasing time order `5.000000 ...`, intrinsics.txt = `512 424 365.5 365.5 257.1 205.3` / Result: PASS
   asserted in tests/export_test.cpp; `ctest -R export_test -V` -> `export_test passed`
3. Depth scaling -- Given: same / When: read depth/<t>.png at principal point (205,257) / Then: CV_16UC1 512x424, value (1000+i)*5 / Result: PASS
   `5: depth[205,257] frame 0 = 5000`. Red-green: with kTumDepthPerMm = 1.0 ->
   `Assertion 'd.at<std::uint16_t>(205, 257) == (1000 + i) * 5' failed`, `0% tests passed`; restored -> passes.
4. Registered colour -- Given: same / When: read rgb/<t>.png / Then: CV_8UC3 512x424, BGR ≈ (200,100,50) at principal point / Result: PASS (asserted in export_test)
5. Refuses to overwrite / bad input -- Given: non-empty OUT_DIR, or missing IN_DIR / When: exportTum / Then: throws, existing files untouched / Result: PASS
   `rejected as expected: .../tum exists and is not an empty directory`
   `rejected as expected: .../missing is not a recording (no readable recording.json)` (out dir not created)
   `rejected as expected: .../rec/frames.csv: timestamps not strictly increasing at row 1`
6. CLI exit codes (C4.1) -- When: no args, `--format bogus a b`, one positional / Then: exit 2 + usage on stderr; `--help` exit 0; missing IN_DIR exit 1 with message; valid export exit 0 / Result: PASS
   `export_test_cli` (tests/export_cli_test.sh) -> `export_cli_test passed`; success path in export_test:
   `exported 5 frames to .../tum_cli (tum)`, same associations as the library export. By hand: no args ->
   `kvs_export: --format is required` + usage, `exit=2`; `/nonexistent` -> `... is not a recording ...`, `exit=1`
7. C4.1 check -- `nix develop --command ctest --test-dir build -R export_test --output-on-failure` / Result: PASS
   `100% tests passed out of 2` (export_test, export_test_cli). Full suite: `100% tests passed out of 6`.

## Report
### Summary
`kvs_export --format tum IN_DIR OUT_DIR` exports a recording to TUM RGB-D (registered colour + undistorted depth
×5, index files, intrinsics.txt). The recording parser/decoder moved out of RecordingPlayer into RecordingReader so
the player and the exporter share it.
### Files Changed
- `src/recording_reader.{h,cpp}` -- new: synchronous v1 reader (parse + `load(i)` with registration); `PlaybackError` moved here
- `src/recording_player.{h,cpp}` -- now a timing/loop thread on top of RecordingReader (behaviour unchanged)
- `src/dataset_export.{h,cpp}` -- new: `exportTum`, `ExportError`
- `tools/kvs_export.cpp` -- new CLI (arg parsing, exit codes)
- `tests/export_test.cpp`, `tests/export_cli_test.sh` -- new tests; `CMakeLists.txt` -- libs, binary, tests
### Challenges & Resolutions
- TUM names files by timestamp, so equal timestamps would overwrite frames -> export fails on non-increasing
  timestamps instead of silently losing frames.
- Depth source: raw depth is distorted and not aligned with the registered colour -> export the undistorted depth.
### Learnings
- `ctest -R` is a regex: extra tests named `export_test_*` are covered by the contract check.
