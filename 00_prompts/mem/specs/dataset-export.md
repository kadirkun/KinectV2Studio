# Dataset Export

## Current State
`kvs_export --format tum IN_DIR OUT_DIR` converts a recording (format v1) into a TUM RGB-D dataset. Each frame is
decoded with `RecordingReader`, which recomputes undistorted depth and registered colour from `calibration.json`;
the export writes the registered 512x424 colour and the undistorted depth it is aligned to, so the IR camera
intrinsics apply to both images. Open3D/Redwood (`--format open3d`) is KVS-15.

## Key Files
- `src/dataset_export.{h,cpp}` -- `exportTum`, `ExportError`; static lib `dataset_export` (links `recording_reader`)
- `tools/kvs_export.cpp` -- CLI: argument parsing, exit codes, error messages; binary `kvs_export`
- `tests/export_test.cpp` -- synthetic 5-frame recording -> TUM: layout, timestamps, depth ×5, colour, intrinsics,
  refuses non-empty out dir / bad recording / non-increasing timestamps; runs the CLI success path (argv[1])
- `tests/export_cli_test.sh` -- ctest `export_test_cli`: exit codes 2/1/0 and messages

## Interfaces
CLI (contract C4.1): `kvs_export --format tum IN_DIR OUT_DIR`; `--help`/`-h` usage on stdout, exit 0.
- exit 0: prints `exported N frames to OUT_DIR (tum)`
- exit 2 + usage on stderr: no/unknown `--format`, unknown option, not exactly two positionals
- exit 1 + `kvs_export: <message>`: unreadable recording (`PlaybackError`), OUT_DIR exists and is not an empty dir,
  non-increasing timestamps, write failure (`ExportError`)

`std::size_t exportTum(recordingDir, outDir)` -- returns frames written; throws `ExportError` / `PlaybackError`.
Validates the recording and timestamps before creating anything in outDir.

TUM layout (OUT_DIR):
```
rgb/<t>.png         512x424 8-bit BGR registered colour, 0 = unmapped
depth/<t>.png       512x424 16-bit undistorted depth, mm × 5 (5000 per metre), 0 = invalid, saturates past 13.1 m
rgb.txt, depth.txt  TUM header comments (3 lines) + `<t> rgb/<t>.png` / `<t> depth/<t>.png`
associations.txt    `<t> rgb/<t>.png <t> depth/<t>.png` (rgb and depth are the same frame: identical times)
intrinsics.txt      2 comment lines + `512 424 fx fy cx cy` (IR camera, 9 significant digits)
```
`<t>` = recording `timestamp_ms / 1000` printed exactly with 6 decimals (`5.100000`); sensor clock, arbitrary epoch.

## Conventions
- Never overwrites: OUT_DIR must not exist or be an empty directory.
- Timestamps must be strictly increasing: TUM names files by time, so equal ones would collide (fail, don't drop).

## Details
- Depth is the undistorted depth, not the raw recorded one: only that one is pixel-aligned with the registered
  colour. At the principal point both are equal, which is what the test checks.
- `Registration::apply` runs with its default edge filter, so colour pixels at depth discontinuities are 0.

## Related
- `mem/specs/recording.md` -- format v1, `RecordingReader`, calibration.json

## Last Updated
2026-11-15 -- KVS-14
