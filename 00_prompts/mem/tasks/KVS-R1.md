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

## KVS-02 -- PASS
1. Build + tests -- PASS (Full suite).
2. Live screenshot (default pipeline) -- PASS: `time timeout 60 ./build/kinect_viewer --screenshot …/KVS-R1-live.png --frames 300 --hover 815 111` → exit 0. Viewed: live Colour, Depth (turbo), IR (grey) and Registered images. Sidebar shows "Device: streaming", Serial 044154341047, Firmware 4.0.3917.0, Pipeline cl, and Colour/Depth/IR FPS 29.6. The only `[Error]` line is the intended VA-API `vaInitialize` one.
3. CPU pipeline -- PASS: `--pipeline cpu --frames 300` → exit 0; viewed: Pipeline cpu, all four panels live, FPS 12.6; only `[Error]` is the VA-API line.
4. CUDA unsupported -- PASS: `--pipeline cuda --frames 30` → exit 0; viewed: sidebar shows red "Error" and "CUDA pipeline not supported by this libfreenect2 build (use nix develop .#cuda)"; panels show "No stream (see sidebar)".
5. Bad pipeline arg -- PASS: `--pipeline foo` → exit 2 with usage.
6. No device -- PASS (KVS-01 scenario 4 run).
7. Clean shutdown -- PASS: `time timeout 60 ./build/kinect_viewer --screenshot …/KVS-R1-short.png --frames 60` → `real 0m1.862s` total for device open, 60 frames (~1 s at 60 Hz vsync) and shutdown, so shutdown takes well under 2 s. Log ends `[Freenect2DeviceImpl] closed` / `already closed, doing nothing` with no errors after the screenshot. The 300-frame live run took `real 0m6.066s` (5 s of frames). A window close leaves `main` through the same RAII destructors.
8. Auto → CPU without OpenCL -- PASS: `env OCL_ICD_VENDORS=…/empty-icd timeout 60 ./build/kinect_viewer --screenshot …/KVS-R1-nocl.png --frames 300` → exit 0, `grep -c OpenCL` → 0; viewed: Pipeline cpu, all four panels live, FPS 12.1.
Extra: `--pipeline gl --frames 300` → exit 0, no GLFW errors; viewed: Pipeline gl, all four panels live, FPS 30.4.

## KVS-03 -- PASS
1. Build + tests -- PASS (Full suite; the test includes the `depthReadout` asserts).
2. Registered panel live -- PASS (KVS-02 scenario 2 run): the Registered panel shows the room in colour on the depth grid, with the TV, picture and couch lined up with the Depth panel. Pixels with invalid depth are black.
3. Hover readout valid -- PASS: same run, the tooltip over the back wall reads `149, 116: 3991 mm`. About 4 m fits the scene and the red end of the colormap.
4. Hover readout invalid -- PASS: `--screenshot …/KVS-R1-invalid.png --frames 300 --hover 1100 219` (window 1537x490) → exit 0; the tooltip over the black lower-left depth area reads `19, 387: —`, with the dash drawn as a line. The first attempt reused `--hover 716 319` from KVS-03, which missed the image in this layout and showed no tooltip. That's a layout difference, not a bug. The no-device run with `--hover` shows no tooltip.
5. Clean shutdown -- PASS (KVS-02 scenario 7).
6. Bad `--hover` args -- PASS: `--hover 10`, `--hover a b`, `--hover -5 3` → each exits 2 with usage.

## KVS-04 -- PASS
`mem/specs/viewer.md` exists (63 lines) and is listed in the `memory.md` Spec Index. Its CLI section (`--pipeline`, `--screenshot`, `--frames`, `--hover`) matches the usage text in `src/main.cpp`, and its file list matches `src/` and `tests/`.

## Verdict
Every task passes and every acceptance item of KVS-R1 is covered → merge.
