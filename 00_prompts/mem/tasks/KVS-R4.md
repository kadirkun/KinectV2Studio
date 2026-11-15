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
