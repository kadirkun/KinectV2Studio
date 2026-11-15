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
