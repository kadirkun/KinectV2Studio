# KVS-R1 -- Phase Review: Kinect Viewer

All runs fresh on 2026-11-15, from the worktree root inside `nix develop --command`, code at 6b7a12e. Logs and screenshots in ROOT `00_prompts/mem/logs/KVS-R1-*`. No `mem/contracts.md`, so there are no contract checks.

## Environment
- Sensor: `lsusb -d 045e:` → `Bus 002 Device 003: ID 045e:02c4 Microsoft Corp. Xbox NUI Sensor`.
- usbfs_memory_mb couldn't be read (the sandbox blocks `/sys` reads). The live runs below stream at about 30 FPS with no lost-packet lines, so usbfs memory is high enough.
- The window size changes between runs (the tiling compositor gave 1102x681 and later 1537x490 logical), so `--hover` coordinates must be picked per layout.

## Full suite
`bash -c 'cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build --clean-first && ctest --test-dir build --output-on-failure'` → exit 0; `grep -c warning:` on the log → 0; `1/1 Test #1: frame_convert_test ... Passed`, `100% tests passed out of 1`. (`KVS-R1-build.log`)

## KVS-01 -- PASS
1. Clean build -- PASS (Full suite above).
2. Conversion tests -- PASS (Full suite above).
3. Red-green -- PASS: commented out `bgr.setTo(cv::Scalar::all(0), depth <= 0.0f)` in `src/frame_convert.cpp` → `frame_convert_test.cpp:19: Assertion 'px(rgba, 0) == cv::Vec4b(0, 0, 0, 255)' failed`, `0% tests passed, 1 tests failed out of 1`; restored → `100% tests passed out of 1`, `git status` clean.
4. No-device screenshot -- PASS: `timeout 60 bwrap --dev-bind / / --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb ./build/kinect_viewer --screenshot …/KVS-R1-nodevice.png --frames 30 --hover 815 111` → exit 0, `[Freenect2Impl] found 0 devices`, `screenshot written … (2074x661, window 1537x490)`. Viewed: sidebar shows "No Kinect v2 detected" and the plug-in hint, all four titled panels show "No Kinect v2 detected", and there is no tooltip.
5. Bad args -- PASS: `--frames abc` → exit 2 with usage.
