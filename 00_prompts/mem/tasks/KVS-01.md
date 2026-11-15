# KVS-01 -- App shell: CMake, GLFW+ImGui window, frame_convert, no-device state, --screenshot

## Spec
- Root `CMakeLists.txt`: C++17, `-Wall -Wextra`, Ninja; Dear ImGui via FetchContent pinned to a tag (GLFW + OpenGL3 backends); links GLFW, OpenGL, OpenCV, libfreenect2.
- `kinect_viewer` opens one GLFW window: a sidebar plus four panels (Colour, Depth, IR, Registered).
- `frame_convert` (pure, no GL, no hardware): depth (mm, float) → colormapped RGBA with a configurable range, invalid (0) black; IR (float 0–65535) → normalised greyscale RGBA; depth-at-pixel lookup (out of bounds → 0). Assert-based ctest.
- If libfreenect2 enumerates no device, the UI shows "No Kinect v2 detected"; the app never crashes or hangs.
- `--screenshot FILE --frames N`: render N frames, write the framebuffer to FILE (PNG), exit 0.
- Not in scope: capture thread, live frames, FPS, registration, hover readout (KVS-02/03).

## Assumptions (checked)
- Dev shell provides cmake 4.3.4, g++ 15.3, pkg-config modules `freenect2` 0.2.0 (pc file version; package 0.2.1), `glfw3` 3.4.0, `opencv4` 4.13.0 — verified with `nix develop --command pkg-config --modversion ...`.
- freenect2 ships a CMake config (`lib/cmake/freenect2`) but pkg-config is the simpler common path for all three; use `pkg_check_modules(... IMPORTED_TARGET)`.
- A display is available to the worker (WAYLAND_DISPLAY=wayland-1, DISPLAY=:0), so the `--screenshot` run can open a real window.
- The Kinect is not plugged in: only the no-device path is checked here.
- No git remote exists: step commits are local only.

## Proof Scenarios
1. Clean build -- Given: fresh `build/` / When: configure + build in `nix develop` / Then: exit 0, no warnings from `src/` or `tests/`.
2. Conversion tests -- Given: build / When: `ctest --test-dir build --output-on-failure` / Then: `frame_convert_test` passes (depth range → colormap, 0 → black, IR scaling+saturation, depth-at-pixel incl. out of bounds).
3. Test fails when logic breaks -- Given: invalid-depth branch removed / When: ctest / Then: test fails; restored → passes.
4. No-device screenshot -- Given: no sensor / When: `timeout 60 ./build/kinect_viewer --screenshot 00_prompts/mem/logs/viewer.png --frames 30` / Then: exit 0, PNG exists; viewed with Read it shows sidebar, four titled panels and "No Kinect v2 detected".
5. Bad args -- When: `./build/kinect_viewer --frames abc` / Then: non-zero exit with a usage message, no window hang.

## Dependencies
- Dear ImGui `v1.93.0` (latest release tag, from `git ls-remote --tags https://github.com/ocornut/imgui.git` on 2026-11-15), commit c1aaac65e896a45f81f47a4d68f9959e0f86c859.
