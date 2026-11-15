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

## Report
