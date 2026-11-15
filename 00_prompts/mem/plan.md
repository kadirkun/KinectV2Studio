# Plan -- KinectV2Studio Viewer

## Overview
A C++ desktop app (one GLFW window, Dear ImGui UI) that shows the Kinect v2's live colour, depth, IR and registered colour+depth streams, with device info, per-stream FPS and a hover readout of depth in mm.

## Approach
- **Build:** CMake + Ninja at the repo root, built inside `nix develop` (deps from `flake.nix`: libfreenect2, GLFW, OpenGL, OpenCV). Dear ImGui (GLFW + OpenGL3 backends) comes in through CMake `FetchContent` at a pinned tag; no flake change needed.
- **Layout:** `CMakeLists.txt`, `src/` (domain-named files: `main.cpp`, `kinect_device.*` capture, `frame_convert.*` pure image conversions, `viewer_ui.*` ImGui panels), `tests/` (ctest executables, no test framework — assert-based).
- **Capture:** a `KinectDevice` owns libfreenect2 (`Freenect2`, `Freenect2Device`, `SyncMultiFrameListener`, `Registration`) on its own thread and publishes the latest frame set behind a mutex. The UI thread uploads the latest frames to GL textures each frame. Never block the UI on the sensor.
- **Depth pipeline:** `--pipeline cpu|gl|cl|cuda`. Default tries CL and falls back to CPU. This machine has **no OpenCL ICD**, so CPU is the effective default; `gl` must not fight the viewer's own GLFW context.
- **Conversions** (pure functions, unit-tested without hardware): depth (mm, float) → colormapped RGBA with a configurable range; IR (float, 0–65535) → normalised greyscale; depth pixel lookup for the hover readout.
- **No device:** the app opens anyway and shows a clear "No Kinect v2 detected" panel; it never crashes or hangs without the sensor.
- **Verification hook:** `--screenshot FILE.png --frames N` renders N frames, writes the window framebuffer (`glReadPixels` → `cv::imwrite`) and exits 0. This is how workers and the Phase Review check the UI without clicking.

## Behaviors
{behaviors: architecture, cpp}

## Technical Decisions
- **Decision:** GLFW + Dear ImGui over OpenCV highgui or Qt -- **Rationale:** user choice; one window with panels and a sidebar, deps already in the flake.
- **Decision:** CPU depth pipeline as the effective default -- **Rationale:** no OpenCL ICD on this host; CUDA build is the separate `nix develop .#cuda` shell.
- **Decision:** the app takes its own screenshots -- **Rationale:** a Wayland session has no screenshot tool in the flake; a built-in flag is deterministic and testable.

## Hardware
The Kinect v2 is **not plugged in at planning time**. Implementation tasks build, unit-test and run the no-device path. The Phase Review runs against the real sensor via the `kinect-run` skill; if the sensor isn't enumerated it blocks with `needs-human`.

## Boundaries
- **In scope:** live colour, depth, IR and registered colour+depth views; device serial/firmware, depth pipeline in use and per-stream FPS; depth-in-mm hover readout; no-device state; `--screenshot` check mode.
- **Out of scope:** recording/playback, point clouds/3D view, audio, body tracking (not in libfreenect2), multiple sensors, packaging/install.
