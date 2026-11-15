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
