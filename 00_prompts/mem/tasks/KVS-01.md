# KVS-01 -- App shell: CMake, GLFW+ImGui window, frame_convert, no-device state, --screenshot

## Spec
- Root `CMakeLists.txt`: C++17, `-Wall -Wextra`, Ninja; Dear ImGui via FetchContent pinned to a tag (GLFW + OpenGL3 backends); links GLFW, OpenGL, OpenCV, libfreenect2.
- `kinect_viewer` opens one GLFW window: a sidebar plus four panels (Colour, Depth, IR, Registered).
- `frame_convert` (pure, no GL, no hardware): depth (mm, float) → colormapped RGBA with a configurable range, invalid (0) black; IR (float 0–65535) → normalised greyscale RGBA; depth-at-pixel lookup (out of bounds → 0). Assert-based ctest.
- If libfreenect2 enumerates no device, the UI shows "No Kinect v2 detected"; the app never crashes or hangs.
- `--screenshot FILE --frames N`: render N frames, write the framebuffer to FILE (PNG), exit 0.
- Not in scope: capture thread, live frames, FPS, registration, hover readout (KVS-02/03).

## Dependencies
- Dear ImGui `v1.93.0` (latest release tag, from `git ls-remote --tags https://github.com/ocornut/imgui.git` on 2026-11-15), commit c1aaac65e896a45f81f47a4d68f9959e0f86c859.
