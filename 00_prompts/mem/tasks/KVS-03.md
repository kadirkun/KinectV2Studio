# KVS-03 -- Registered colour+depth panel and depth hover readout

## Spec
- `KinectDevice` builds a `libfreenect2::Registration` from the device's IR and colour camera params once streaming has started, and runs `Registration::apply(colour, depth, &undistorted, &registered)` on every frame set on the capture thread. `FrameSet` gains `registered` (CV_8UC4, 512x424, same channel order as colour; unmapped pixels 0).
- The Registered panel shows it (aspect-fit like the other panels).
- Hovering the Depth panel image shows a tooltip `x, y: <mm> mm` for the depth pixel under the cursor (raw depth frame coordinates, 0..511 / 0..423); depth 0 (invalid) shows `x, y: —`. The label is a pure function in `frame_convert` with a unit test.
- `--hover X Y` (window coordinates) feeds that mouse position to ImGui every frame, so `--screenshot` can capture the readout without a human. Verification hook only, like `--screenshot`.
- Not in scope: hover over other panels, undistorted depth display.

## Assumptions (checked 2026-11-15)
- Sensor plugged in: `lsusb -d 045e:` → `045e:02c4 Xbox NUI Sensor`.
- `registration.h` (0.2.1): `Registration(IrCameraParams, ColorCameraParams)`; `apply(const Frame* rgb, const Frame* depth, Frame* undistorted, Frame* registered, bool enable_filter = true, ...)`; undistorted/registered are caller-allocated 512x424x4 frames. Camera params come from the device and are valid after `start()` (Protonect builds Registration after start).
- Registered pixels are copied 32-bit colour pixels, so their byte order matches the colour frame (`colourIsBgr`).
- Depth panel shows the raw (not undistorted) depth frame, so hover coordinates index `FrameSet::depth` directly via `frame_convert::depthAt`.
- Open question: whether ImGui's default font has a glyph for U+2014 "—". Checked in the screenshot (scenario 4); if it renders as "?", the font needs that glyph range.

## Proof Scenarios
1. Build + tests -- Given: fresh configure / When: build + `ctest` in `nix develop` / Then: exit 0, no warnings from `src/`/`tests/`; `frame_convert_test` covers the readout label (valid mm and 0 → "—").
2. Registered panel live -- Given: sensor plugged in / When: `timeout 60 ./build/kinect_viewer --screenshot 00_prompts/mem/logs/KVS-03-live.png --frames 300` / Then: exit 0; PNG shows the Registered panel with a colour image aligned to the depth view (scene colours where depth is valid, black where not), the other three panels still live; no new `[Error]` lines (the VA-API one is expected).
3. Hover readout valid -- When: same with `--hover <X Y in the Depth panel image over a surface>` / Then: tooltip `x, y: N mm` with x in 0..511, y in 0..423 and N plausible for the scene (500..4500).
4. Hover readout invalid -- When: `--hover` over a black (invalid) depth pixel, or no-device run with `--hover` / Then: tooltip `x, y: —` rendered as an em dash (not "?"); no-device run shows no tooltip and exits 0.
5. Clean shutdown still bounded -- When: scenario 2 run / Then: `time` real well under the 2 s shutdown budget beyond streaming; log ends `[Freenect2DeviceImpl] closed`.
6. Bad `--hover` args -- When: `--hover 10` or `--hover a b` / Then: exit 2 with usage.

## Verification (2026-11-15, fresh, code at 16b1ad0, from the worktree root inside `nix develop --command`; logs in ROOT `00_prompts/mem/logs/KVS-03-*`)
Note: `--hover` takes **window** coordinates. On this host the window is 1102x681 while the framebuffer/screenshot is 1487x919 (scale ≈1.35); the screenshot line now prints both sizes.
1. Build + tests -- Result: PASS
   `bash -c 'cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build --clean-first && ctest --test-dir build --output-on-failure'` → exit 0; `grep -c warning:` → 0; `1/1 Test #1: frame_convert_test ... Passed`, `100% tests passed out of 1` (test asserts `depthReadout(12, 345, 1234.4f) == "12, 345: 1234 mm"` and `depthReadout(0, 0, 0) == "0, 0: —"`).
2. Registered panel live -- Result: PASS
   `bash -c "time timeout 60 ./build/kinect_viewer --screenshot …/KVS-03-live.png --frames 300 --hover 815 111"` → exit 0. Viewed PNG: Registered panel shows the room in colour on the depth grid (TV, picture, couch line up with the Depth panel), black where depth is invalid (top-right window/curtain area, edges); Colour/Depth/IR still live; sidebar Pipeline cl, FPS 29.9 for all three. Only `[Error]` line is the intended VA-API `vaInitialize` one.
3. Hover readout valid -- Result: PASS
   Same run: tooltip `149, 116: 3987 mm` over the back wall (cursor at framebuffer ≈(1100,150) → depth pixel (150,117) by hand from the image rect, matches). ~4 m to the back wall fits the scene and the red end of the 500–4500 mm colormap.
4. Hover readout invalid -- Result: PASS
   `timeout 60 ./build/kinect_viewer --screenshot …/KVS-03-invalid.png --frames 300 --hover 716 319` → exit 0; tooltip `12, 405: —` over the black lower-left depth area, dash drawn as a line (the first attempt via plain text showed `12, 405: ?`, see Challenges).
   No device: `timeout 60 bwrap --dev-bind / / --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb ./build/kinect_viewer --screenshot …/KVS-03-nodevice.png --frames 30 --hover 815 111` → exit 0, `found 0 devices`; viewed: sidebar and all four panels "No Kinect v2 detected", no tooltip.
5. Clean shutdown -- Result: PASS
   Scenario 2 run: `real 0m6.033s` for open (~1 s) + 300 frames at 60 Hz vsync (5 s) + shutdown; log ends `[Freenect2DeviceImpl] closed` / `already closed, doing nothing`, no errors.
6. Bad `--hover` args -- Result: PASS
   `--hover 10`, `--hover a b`, `--hover -5 3` → each exit 2 with `usage: kinect_viewer [--pipeline cpu|gl|cl|cuda] [--screenshot FILE.png [--frames N]] [--hover X Y]`.

## Report
### Summary
`KinectDevice` now runs `Registration::apply` per frame set and publishes the registered colour image; the Registered panel shows it. Hovering the Depth panel shows a tooltip `x, y: N mm` (`x, y: —` for invalid). `--hover X Y` holds the mouse there so a screenshot can show the readout. All 6 scenarios pass.
### Files Changed
- `src/kinect_device.{h,cpp}` -- `Registration` built after `start()`, `FrameSet::registered`
- `src/viewer_ui.{h,cpp}` -- Registered texture, `depthMm_`, hover tooltip, `textWithEmDash`; removed the "Not available yet" placeholder path
- `src/frame_convert.{h,cpp}` -- `depthReadout(x, y, mm)`
- `src/main.cpp` -- `--hover X Y`, screenshot line prints window size
- `tests/frame_convert_test.cpp` -- readout label asserts
### Challenges & Resolutions
- ImGui's embedded fonts (ProggyClean, ProggyForever-minimal) have no U+2014, so "—" rendered as "?" → `textWithEmDash` draws the dash as a line (ponytail comment names the TTF upgrade path). The label string stays the literal UTF-8 "—" and is unit-tested.
- First `--hover` guess assumed a 1280x800 window; the compositor gives 1102x681 logical with a 1.35 framebuffer scale → the screenshot line prints the window size.
### Learnings
- With the sync listener the CL pipeline now reaches 30 FPS on colour/depth/IR (KVS-02 measured ~19); the registration step doesn't drop it.
