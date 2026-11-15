# KVS-12 -- Depth filter settings in the sidebar for live devices

## Spec
- Sidebar section "Depth filter" (live device and streaming only; hidden during `--play`): min depth, max depth (metres), bilateral filter, edge-aware filter checkboxes. Defaults = libfreenect2 `Config()` (0.5, 4.5, on, on).
- Applied via `Freenect2Device::setConfiguration`. libfreenect2 0.2.1's `setConfiguration` takes no lock and races the depth processing thread (CL: rebuilds the OpenCL program from the caller thread; CPU: writes params read by `process()`). So `KinectDevice::setDepthConfig` only stores the request; the capture thread applies it inside its streaming loop by `stop()` → `setConfiguration` → `start()` (one path for both the flag and the sidebar).
- Sliders apply on release (`IsItemDeactivatedAfterEdit`), not every drag tick, to avoid a restart per frame.
- `--depth-range MIN MAX` (metres) sets the initial range: the only way to check the cropping headlessly. Rejected with `--play` (nothing to apply it to). Valid: 0.1 <= MIN < MAX <= 8.

## Assumptions (checked)
- `Freenect2Device::Config{MinDepth, MaxDepth (m), EnableBilateralFilter, EnableEdgeAwareFilter}`, default 0.5/4.5/true/true -- checked in the dev shell's `libfreenect2.hpp`.
- `setConfiguration` is unsynchronised (v0.2.1 source of libfreenect2.cpp, opencl/cpu depth processors) -- hence the restart.
- `stop()` then `start()` on the same device works (Protonect's pause does this) -- verified live in proof 3.
- Only `main.cpp` knows whether the source is a device or a player; the UI gets a nullable config pointer.

## Proof Scenarios
1. Build + full ctest -- Given: worktree / When: configure, build, ctest / Then: exit 0, all tests pass, no new warnings.
2. Bad args -- When: `--depth-range 2 1`, `--depth-range 0 9`, `--depth-range 1 2 --play X` / Then: usage, exit 2 each.
3. Live cropping -- Given: sensor connected / When: `--ply A.ply --frames 120` and `--depth-range 0.5 1.5 --ply B.ply --frames 120` / Then: both exit 0, max z of A > 1.5 m, max z of B <= 1.5 m (+ small tolerance), B has fewer points.
4. Live restart path -- the capture thread applies every pending config (including `--depth-range`) only inside the streaming loop via stop/setConfiguration/start, so scenario 3 exercises the same path the sidebar uses. Then: run log shows no libfreenect2 errors besides the expected vaInitialize line, depth FPS > 0 in the screenshot after the restart.
5. Sidebar -- When: live `--screenshot` / Then: "Depth filter" section visible with sliders and checkboxes; `--play` synthetic recording screenshot shows no such section.

## Verification (2026-11-15, sensor 044154341047 connected, pipeline cl)
1. PASS -- `nix develop --command bash -c 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build && ctest --test-dir build --output-on-failure'` -> no warnings/errors in build output, `100% tests passed out of 5`.
2. PASS -- `./build/kinect_viewer --depth-range 2 1` / `--depth-range 0 9` / `--depth-range 1 2 --play /tmp/x` / `--depth-range 1` -> `exit=2` each.
3. PASS -- `timeout 60 ./build/kinect_viewer --ply logs/KVS-12-A.ply --frames 240` and `... --depth-range 0.5 1.5 --screenshot logs/KVS-12-B.png --ply logs/KVS-12-B.ply --frames 240` -> both exit 0. Checked with a throwaway reader (`logs/ply_zrange.cpp`):
   `KVS-12-A.ply points 182412 z 0.986..4.500 size_ok 1`
   `KVS-12-B.ply points 4091 z 0.539..1.500 size_ok 1`
   B screenshot: depth/registered panels and the 3D cloud show only the near object.
4. PASS -- B log: `stopping... stopped`, `building OpenCL program... built successfully`, `starting... started`, then `ply written`. The only `[Error]` line is the expected vaInitialize one; one `[Info] -2 packets were lost` right after the restart (sequence reset). `--depth-range 1 3 --screenshot --frames 900` (C): Depth FPS 15.0, the same as the default run without a restart (D, 15.0: low light, colour paces the synced listener). C shows the room cropped to 1-3 m, sliders at 1.00/3.00.
5. PASS -- live screenshots B/C/D show "Depth filter" with Min (m), Max (m), Bilateral filter and Edge-aware filter (checked) above Record. `--play recordings/kvs11-synth --screenshot logs/KVS-12-E.png --frames 60` exit 0: sidebar shows Playback info only, no Depth filter section.
Not checked headlessly: dragging the sliders by mouse. They call the same `setDepthConfig` path as `--depth-range`.

## Report
### Summary
The sidebar has depth filter settings for the live sensor (min/max depth, bilateral, edge-aware). There is also a `--depth-range MIN MAX` flag. KinectDevice applies changes on its capture thread by stopping the stream, calling setConfiguration and starting it again.
### Files Changed
- `src/kinect_device.{h,cpp}` -- `DepthConfig` alias, depth limits, `setDepthConfig` (pending request under the mutex), restart-to-apply in the capture loop
- `src/viewer_ui.{h,cpp}` -- `UiActions` return, "Depth filter" sidebar section (live + streaming only)
- `src/main.cpp` -- `--depth-range` flag (rejected with `--play`), wires sidebar edits to the device
### Challenges & Resolutions
- libfreenect2 0.2.1 `setConfiguration` takes no lock and races the depth processing thread (CL rebuilds its program from the calling thread) -> apply only while stopped. Sliders apply on release so a drag doesn't restart the stream every frame.
### Learnings
- A live restart (stop/start) takes well under a second here and keeps the full frame rate.
