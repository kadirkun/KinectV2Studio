# Viewer (kinect_viewer)

## Current State
A C++17 desktop app: one GLFW window (GL 3.3 core) drawn with Dear ImGui, showing a sidebar and a 2x2 grid of
live Kinect v2 panels: Colour, Depth (TURBO colormap, 0.5-4.5 m), IR (greyscale) and Registered (colour mapped onto
the depth image). A `KinectDevice` capture thread owns libfreenect2 and publishes the latest frame set behind a
mutex; the UI thread copies it, uploads GL textures and never blocks on the sensor. Without a sensor the app
still opens and shows "No Kinect v2 detected". `--screenshot` renders N frames, saves the framebuffer and exits.

## Key Files
- `CMakeLists.txt` -- build: OpenCV (core/imgproc/imgcodecs only), GLFW, OpenGL, libfreenect2 (pkg-config), Dear ImGui via FetchContent `v1.93.0`; targets `frame_convert`, `calibration`, `recorder`, `recording_player`, `point_cloud` (static libs), `kinect_viewer`, `*_test` ctests (incl. `point_cloud_test`)
- `src/main.cpp` -- CLI parsing, GLFW/ImGui sessions (RAII), frame loop, `--screenshot` / `--hover` check modes
- `src/frame_source.h` -- `FrameSource` interface (`info`, `latestFrames`, `calibration`), `DeviceInfo`, `FrameSet`
- `src/calibration.{h,cpp}` -- `Calibration` (IR + colour params), JSON `saveCalibration`/`loadCalibration`, `makeRegistration`; static lib `calibration`, tested by `tests/calibration_test.cpp`
- `src/kinect_device.{h,cpp}` -- `KinectDevice : FrameSource`: pipeline choice, capture thread, registration, FPS counters
- `src/point_cloud_view.{h,cpp}` -- `PointCloudView`, the "3D" panel (see point-cloud.md)
- `src/viewer_ui.{h,cpp}` -- `ViewerUi` (sidebar + 4 panels, layout incl. the 3D panel rect, hover readout) and `StreamTexture` (one GL texture per stream); `RecordingStatus`
- `src/recorder.{h,cpp}` -- recording writer (see recording.md)
- `src/recording_player.{h,cpp}` -- `RecordingPlayer : FrameSource`, recording reader for `--play` (see recording.md)
- `src/frame_convert.{h,cpp}` -- pure conversions, no GL/hardware
- `tests/frame_convert_test.cpp` -- assert-based ctest for `frame_convert`

## Interfaces
Build and test (from the repo/worktree root):
```
nix develop --command bash -c 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build && ctest --test-dir build --output-on-failure'
```
Run: `nix develop --command ./build/kinect_viewer [flags]` (wrap checks in `timeout 60`; see skills/kinect-run.md).

Package (flake.nix, KVS-17): `nix build .#kinect-viewer` gives `result/bin/{kinect_viewer,kvs_export}` (CMake `install(TARGETS ...)`), and `nix run . -- [flags]` runs the viewer (`apps.default`). There is no network in the sandbox, so Dear ImGui comes from `fetchFromGitHub` and is passed as `FETCHCONTENT_SOURCE_DIR_IMGUI`. **When you bump `GIT_TAG` in CMakeLists.txt, also bump `rev` and `hash` in flake.nix.** `packages.default` is still libfreenect2. The CUDA unfree allowance matches licence `shortName == "CUDA EULA"`, not package names, because nixpkgs renames CUDA packages. With the live sensor, `--frames 30` is shorter than start-up and only shows "Waiting for frames"; use about 200.

CLI flags (invalid args print usage, exit 2):
- `--pipeline cpu|gl|cl|cuda` -- depth pipeline. Default (`Auto`): `cl` if `clGetPlatformIDs` reports a platform, else `cpu`. `cuda` errors unless libfreenect2 was built with CUDA (`nix develop .#cuda`).
- `--screenshot FILE` -- after N frames, `glReadPixels` the back buffer, write FILE with `cv::imwrite`, print `screenshot written: FILE (FBWxFBH, window WxH)`, exit 0 (1 if the write fails).
- `--ply FILE` -- after N frames write the current point cloud as binary PLY, exit 0 (1 if no cloud yet or the write fails); see point-cloud.md.
- `--frames N` -- frames before `--screenshot` / `--ply`, 1..100000, default 60.
- `--record DIR` -- record (format v1, see recording.md) from the first frame set until exit; exit 1 if DIR can't be
  written or already holds a recording. Without a device nothing is recorded and no DIR is created.
- `--play DIR` -- play the recording in DIR (looping, at recorded timestamps) instead of the sensor; no
  `KinectDevice` is created. Opened before `glfwInit`: a bad DIR prints `cannot play: <reason>` and exits 1 with no
  window. `--play` together with `--record` is a usage error (exit 2).
- `--depth-range MIN MAX` -- initial live depth clipping in metres, `0.1 <= MIN < MAX <= 8` (`kDepthLimitMinM/MaxM`); default 0.5 4.5. Usage error with `--play`. Applied through `setDepthConfig` (a stream restart right after start), the same path as the sidebar.
- `--hover X Y` -- feed a fixed mouse position to ImGui every frame, in **window** coordinates (not framebuffer pixels; on HiDPI these differ, the screenshot line prints both). Used to check the depth readout headlessly.

`KinectDevice` (kinect_device.h):
- `explicit KinectDevice(Pipeline)` -- construct on the main thread after `glfwInit`, before the app window (the gl pipeline makes its own GLFW window and may change hints/current context; main resets hints after).
- `DeviceInfo info() const` -- status `Opening|Streaming|NoDevice|Error`, error text, serial, firmware, pipeline name, colour/depth/IR FPS. Playback-only fields (`playback`, `recording`, `frameIndex`, `frameCount`) stay default for the device.
- `bool latestFrames(FrameSet& out) const` -- copies the latest set if `frames_.id != out.id`.
- `Calibration calibration() const` -- device IR + colour params, read after `start()`; all zero before streaming.
- `void setDepthConfig(const DepthConfig&)` -- any thread; stores the request (`DepthConfig` = `Freenect2Device::Config`: MinDepth/MaxDepth m, bilateral, edge-aware; defaults 0.5/4.5/on/on). The capture loop applies the latest one by `stop()` -> `setConfiguration` -> `start()` (restart fails -> status Error).
- `FrameSet` (frame_source.h): `id` (0 = none), `timestampMs` (depth `Frame::timestamp / 8`; unit 0.125 ms, sensor clock), `colour` CV_8UC4 1920x1080 (+`colourIsBgr`), `depth` CV_32FC1 512x424 mm raw (0 = invalid), `undistorted` CV_32FC1 512x424 mm, `ir` CV_32FC1 512x424 0..65535, `registered` CV_8UC4 512x424 (0 = unmapped).

`FrameSource` (frame_source.h): `info()`, `latestFrames(FrameSet&)`, `calibration()`; implemented by `KinectDevice` and `RecordingPlayer`. `main`, `ViewerUi` and the recorder only use this interface. Calibration and calibration.json: see recording.md.

`frame_convert` (frame_convert.h):
- `depthToRgba(depth, minMm, maxMm)` -- linear map of [min, max] onto `COLORMAP_TURBO` (near = blue), clamped outside, 0 -> black; returns RGBA.
- `irToRgba(ir, maxValue, gamma = 1)` -- grey = 255 * clamp(ir / maxValue, 0, 1)^gamma, saturating above maxValue; returns RGBA. UI uses maxValue 4500, gamma 0.5 (live indoor IR: median ~800, p99 ~4400; KVS-08).
- `depthAt(depth, x, y)` -- mm at pixel, 0 when out of bounds.
- `depthReadout(x, y, mm)` -- `"x, y: 1234 mm"` or `"x, y: —"` for 0.

## Conventions
- Threading: only the capture thread touches libfreenect2 after construction (open, start, depth-config restarts, `waitForNewFrame` with a 100 ms timeout so stop requests are seen, `Registration::apply`). It publishes a fresh `FrameSet` (cloned Mats, never written after) and FPS under `mutex_`; the UI shares the Mat buffers read-only. The destructor sets `stop_`, joins, then stops/closes the device. No detached threads.
- Member order in `KinectDevice` is load-bearing: the listener must be destroyed before the device (its pending frames belong to the pipeline's allocators).
- `Registration` is built after `device->start()` (camera params are read during start).
- `ViewerUi` owns GL textures, so it is destroyed while the GL context is alive (declared after `ImGuiSession` in main).
- Colour and registered textures upload as `GL_BGRA` when `colourIsBgr`; alpha is swizzled to 1 (the 4th byte is undefined).
- Recording: `main` owns a `std::unique_ptr<Recorder>`. A pending start (from `--record` or the sidebar Record button,
  which picks `recordings/<YYYYmmdd-HHMMSS>` in local time) is executed at the first non-empty FrameSet, because the
  device calibration is zero before streaming. Each fresh FrameSet is pushed. `ViewerUi::draw(info, RecordingStatus,
  DepthConfig*)` returns `UiActions{recordClicked, depthConfigChanged}`; Stop resets the recorder (drains and finalises). The button shows only while
  streaming; a start error is shown in the sidebar.
- Depth filter (sidebar, live device and Streaming only; `main` passes `nullptr` in playback, which hides it): Min/Max
  (m) sliders kept >= 0.1 m apart, Bilateral / Edge-aware checkboxes, editing `main`'s `opt.depth` in place. Sliders
  report a change on release (`IsItemDeactivatedAfterEdit`) so a drag restarts the stream once; `main` then calls
  `device->setDepthConfig`. The restart is needed because libfreenect2 0.2.1's `setConfiguration` takes no lock and
  races its depth processing thread (CL rebuilds its program from the calling thread). A restart rebuilds the CL program
  and resumes at full FPS (KVS-12), logging one `-2 packets were lost` line.
- Source: `main` holds either a `RecordingPlayer` (`--play`) or a `KinectDevice` in a `unique_ptr` and uses them
  through `const FrameSource&`. In playback the sidebar shows "Playback", the recording dir, `Frame: i / n`
  (1-based), the recorded serial/firmware/pipeline and playback FPS; the Record button is hidden.
- Layout: fixed 260 px sidebar; the rest split in halves: left half a 2x2 grid of the 2D panels, right half the "3D"
  panel (`ViewerUi::cloudPanelRect`, drawn by `PointCloudView`, see point-cloud.md); images aspect-fit and centred. Panels show "Waiting for frames...", "No Kinect v2 detected" or "No stream (see sidebar)" until a texture exists.

## Details
- FPS: per-stream counter over ~1 s windows, counting only new frame `sequence` numbers.
- Auto pipeline probes OpenCL via `dlopen("libOpenCL.so.1")` because libfreenect2's CL pipeline opens fine with no platform and then never yields depth. Check the no-OpenCL path with `env OCL_ICD_VENDORS=<empty dir>`.
- VA-API colour decoding is broken on the NVIDIA host (no colour frames, segfault on exit), so the constructor sets `LIBVA_DRIVER_NAME` to a bogus value, forcing TurboJPEG. One `[Error] vaInitialize` line at startup is expected.
- Hover readout: only on the Depth panel; mouse position is mapped from the drawn image rect to 512x424 depth pixels. ImGui's default font lacks U+2014, so the em dash is drawn as a line (`textWithEmDash`).
- No-device check with the sensor plugged in: run under `bwrap --dev-bind / / --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb` (see memory.md).
- Out of scope: audio, body tracking, multiple sensors.

## Related
- `00_prompts/skills/kinect-run.md` -- how to run against the real sensor
- `mem/specs/recording.md` -- recording format v1, Calibration, Recorder, RecordingPlayer
- `README.md`, `docs/{usage,recording-format,export-formats,troubleshooting}.md` -- user docs (KVS-18). **When you
  add or change a flag, the recording format or an export layout, update `docs/` too.**

## Last Updated
2026-11-15 -- KVS-18
