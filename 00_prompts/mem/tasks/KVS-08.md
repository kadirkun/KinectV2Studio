# KVS-08 -- IR panel scaling

## Spec
The IR panel is nearly black on a normal indoor scene: it maps [0, 20000] linearly to grey.
Map IR so the scene is readable: scale [0, maxValue] with maxValue ~4500, apply a gamma that
lifts dark values, keep saturation (>= maxValue -> white, 0 -> black). Update the frame_convert test.

Live survey (2026-11-15, 10 frames of a live indoor recording, raw IR from `ir/*.png`):
`p1=52 p5=99 p25=327 p50=783 p75=1468 p90=1796 p95=2503 p99=4401 p99.9=5785`, 0 pixels at 65535.
With the old mapping the median maps to grey 10/255; with 4500 + gamma 0.5 it maps to ~106/255.

## Assumptions
- Only `viewer_ui.cpp` calls `irToRgba` (grep: `src/viewer_ui.cpp:194`, plus the test) -- verified.
- Recorded IR (`ir/*.png`) is raw IR and unaffected; only display changes -- verified (`recorder.cpp` writes `frames.ir`, not the RGBA).
- Gamma as `out = 255 * clamp(ir / maxValue, 0, 1) ^ gamma` with gamma < 1 brightens darks; a default `gamma = 1` keeps the old linear behaviour for any other caller.

## Proof Scenarios
1. Gamma mapping unit test -- Given: IR values 0, 1125, 4500, 65535 with maxValue 4500, gamma 0.5 / When: `irToRgba` / Then: 0 -> black, 1125 (0.25) -> 128 (0.5*255=127.5), 4500 and 65535 -> white (saturation); linear gamma=1 case still passes / Result:
2. Full build + ctest pass -- `nix develop --command bash -c 'cmake --build build && ctest --test-dir build --output-on-failure'` exits 0 / Result:
3. Live IR panel readable -- Given: sensor connected / When: `timeout 60 ./build/kinect_viewer --screenshot 00_prompts/mem/logs/kvs08-ir.png --frames 400` / Then: IR panel shows a recognisable room (furniture edges visible), bright reflective spots white / Result:

## Report
