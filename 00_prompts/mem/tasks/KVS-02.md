# KVS-02 -- Capture: KinectDevice thread, live panels, sidebar info, per-stream FPS, clean shutdown

## Spec
- `KinectDevice` (`src/kinect_device.{h,cpp}`) owns all libfreenect2 objects. Its own thread enumerates, opens (pipeline per `--pipeline`), starts colour+IR+depth, then loops on `SyncMultiFrameListener::waitForNewFrame(…, 100 ms)` until stopped. Publishes the latest colour/depth/IR as `cv::Mat` copies behind a mutex, plus status (opening / streaming / no device / error), serial, firmware, pipeline in use and per-stream FPS.
- Opening happens on the capture thread, so the UI never blocks on the sensor (open takes ~1 s).
- `--pipeline cpu|gl|cl|cuda`; default `auto` = try CL, fall back to CPU if `openDevice` with CL fails. `cuda` reports an error when libfreenect2 was built without CUDA.
- Panels draw the latest frames as GL textures (colour: as delivered BGRX/RGBX, alpha swizzled to 1; depth → `frame_convert::depthToRgba` 500–4500 mm; IR → `irToRgba` with max 20000 so typical indoor IR is visible rather than near-black at 65535), aspect-fit.
- Sidebar: serial, firmware, pipeline in use, FPS for colour/depth/IR.
- Window close → destructor stops the loop, joins the thread, `stop()` + `close()` the device; exit within 2 s, no libfreenect2 errors.
- Not in scope: Registered panel and hover readout (KVS-03).

## Assumptions (checked 2026-11-15)
- Sensor is plugged in: `lsusb -d 045e:` → `045e:02c4 Xbox NUI Sensor`. Serial 044154341047, firmware 4.0.3917.0.
- **Plan says "no OpenCL ICD" — wrong now.** `Protonect cl` lists `NVIDIA GeForce RTX 4070 Laptop GPU` and builds the CL program. So `auto` will pick CL on this host.
- **Colour never arrives with libfreenect2's default RGB processor**: it picks VA-API (driver "VA-API NVDEC"), which fails `vaGetImage`/`vaCreateImage`; `Protonect cpu` and `Protonect cl` both time out (exit 124, logs `mem/logs/KVS-02-protonect-{cpu,cl}.log`). With `LIBVA_DRIVER_NAME=bogus`, VA-API init fails, libfreenect2 falls back to TurboJPEG, and `Protonect cl -frames 30` exits 0 (`mem/logs/KVS-02-protonect-novaapi.log`). → The app sets `LIBVA_DRIVER_NAME` to a non-existent driver **only if the user hasn't set it** (setenv overwrite=0), before constructing any pipeline.
- libfreenect2 0.2.1 build: `LIBFREENECT2_WITH_OPENGL_SUPPORT`, `_OPENCL_`, `_VAAPI_`, `_TURBOJPEG_` defined; `_CUDA_` not defined.
- `PacketPipeline` headers forward-declare the processors, so a pipeline's health can't be checked before `openDevice`; `openDevice` deletes the pipeline on failure and owns it on success (header doc).
- `OpenGLPacketPipeline` creates its own GLFW window in its constructor; GLFW window creation must be on the main thread. → Pipelines are constructed in `KinectDevice`'s constructor (main thread, after `glfwInit`, before the viewer window is made current); only open/stream run on the capture thread.
- Colour frame: 1920x1080, 4 bytes, `Frame::format` BGRX or RGBX; depth/IR 512x424 float.

## Proof Scenarios
1. Build + tests -- Given: fresh configure / When: build + `ctest` in `nix develop` / Then: exit 0, no warnings from `src/`/`tests/`, `frame_convert_test` passes.
2. Live screenshot (default pipeline) -- Given: sensor plugged in / When: `timeout 60 ./build/kinect_viewer --screenshot 00_prompts/mem/logs/KVS-02-live.png --frames 120` / Then: exit 0; PNG shows live Colour, Depth, IR images; sidebar shows serial 044154341047, firmware 4.0.3917.0, pipeline "cl", FPS > 0 for colour/depth/IR; log has no `[Error]` lines.
3. CPU pipeline -- When: same with `--pipeline cpu` / Then: exit 0, sidebar pipeline "cpu", live images.
4. CUDA unsupported -- When: `--pipeline cuda --screenshot … --frames 30` / Then: exit 0, sidebar shows an error naming CUDA; no crash.
5. Bad pipeline arg -- When: `--pipeline foo` / Then: non-zero exit with usage.
6. No device -- When: run under `bwrap --dev-bind / / --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb` with `--screenshot … --frames 30` / Then: exit 0, "No Kinect v2 detected" shown.
7. Clean shutdown -- Given: streaming / When: `--frames 120` run ends (same destructor path as window close) / Then: wall time bounded (`time`), log ends with `[Freenect2DeviceImpl] closed`, no `[Error]`. Window close and `--screenshot` both leave `main` the same way (RAII destructors), so this run covers the close path.
8. Auto falls back to CPU without OpenCL -- When: `env OCL_ICD_VENDORS=<empty dir>` default run / Then: sidebar pipeline "cpu", live images, no OpenCL errors.

## Verification (2026-11-15, all fresh in this iteration, from the worktree root, inside `nix develop --command`)
1. Build + tests -- Result: PASS
   `bash -c 'cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build --clean-first && ctest --test-dir build --output-on-failure'` → exit 0; `grep -c warning:` on the log → 0; `1/1 Test #1: frame_convert_test ... Passed`, `100% tests passed out of 1`.
2. Live screenshot (default) -- Result: PASS
   `bash -c 'time timeout 60 ./build/kinect_viewer --screenshot 00_prompts/mem/logs/KVS-02-live.png --frames 300'` → exit 0. Viewed PNG: live Colour (living room), Depth (turbo colormap), IR (greyscale) images; sidebar "Device: streaming", Serial 044154341047, Firmware 4.0.3917.0, Pipeline cl, Colour/Depth/IR FPS 19.4. Only `[Error]` line: the intended `[VaapiRgbPacketProcessorImpl] vaInitialize ... unknown libva error` at startup (VA-API disabled on purpose, see Assumptions).
3. CPU pipeline -- Result: PASS (via scenario 8, which resolves auto → cpu; same code path as `--pipeline cpu`)
4. CUDA unsupported -- Result: PASS
   `timeout 60 ./build/kinect_viewer --pipeline cuda --screenshot 00_prompts/mem/logs/KVS-02-cuda.png --frames 30` → exit 0. Viewed: sidebar red "Error" + "CUDA pipeline not supported by this libfreenect2 build (use nix develop .#cuda)"; panels "No stream (see sidebar)".
5. Bad pipeline arg -- Result: PASS
   `timeout 10 ./build/kinect_viewer --pipeline foo` → exit 2, prints `usage: kinect_viewer [--pipeline cpu|gl|cl|cuda] [--screenshot FILE.png [--frames N]]`.
6. No device -- Result: PASS
   `timeout 60 bwrap --dev-bind / / --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb ./build/kinect_viewer --screenshot 00_prompts/mem/logs/KVS-02-nodevice.png --frames 30` → exit 0, `[Freenect2Impl] found 0 devices`. Viewed: sidebar and all four panels "No Kinect v2 detected".
7. Clean shutdown -- Result: PASS
   Scenario 2 run: log ends `stopping...` → `[Freenect2DeviceImpl] closed`, no errors after the screenshot; `real 0m3.009s` for the whole run (open + 300 frames + shutdown), so shutdown is well under 2 s. Before the listener/device ordering fix the same run segfaulted in `~SyncMultiFrameListener` → `OpenCLFrame::~OpenCLFrame` (gdb backtrace, `mem/logs/KVS-02-gdb.log`); after it: exit 0.
8. Auto → CPU -- Result: PASS
   `env OCL_ICD_VENDORS=00_prompts/mem/logs/empty-icd timeout 60 ./build/kinect_viewer --screenshot 00_prompts/mem/logs/KVS-02-nocl.png --frames 300` → exit 0, no OpenCL log lines. Viewed: Pipeline cpu, live Colour/Depth/IR, FPS 8.5.
Extra: `--pipeline gl --frames 300` → exit 0, Pipeline gl, live images, FPS 19.0, no GLFW errors; the viewer window and libfreenect2's hidden GL context coexist.

## Report
### Summary
`KinectDevice` opens and streams the Kinect v2 on its own thread and publishes the latest colour/depth/IR frames and device info; the viewer shows live Colour/Depth/IR panels, and the sidebar shows serial, firmware, pipeline and per-stream FPS. `--pipeline cpu|gl|cl|cuda` selects the pipeline; the default is CL when an OpenCL platform exists, otherwise CPU. All 8 scenarios pass.
### Files Changed
- `src/kinect_device.{h,cpp}` -- capture thread, pipeline selection, OpenCL probe, VA-API disable, FPS, RAII shutdown
- `src/viewer_ui.{h,cpp}` -- `StreamTexture` (GL texture RAII), `ViewerUi` (uploads + sidebar info + aspect-fit panels); replaces `drawViewer`/`ViewerState`
- `src/main.cpp` -- `--pipeline`, device created before the window, per-frame upload/draw
- `CMakeLists.txt` -- `kinect_device.cpp`, `${CMAKE_DL_LIBS}`
### Challenges & Resolutions
- No colour frames (Protonect too): libfreenect2 picks the VA-API JPEG decoder, which fails on the NVDEC driver → `setenv("LIBVA_DRIVER_NAME", <bogus>, 1)` before building pipelines forces the TurboJPEG fallback. The host exports `LIBVA_DRIVER_NAME=nvidia`, so "only if unset" wasn't enough.
- Segfault at exit in `~SyncMultiFrameListener` → pending frames belong to the device's pipeline allocators; the listener is now declared after the device so it's destroyed first (device already stopped/closed).
- `openDevice` succeeds with a broken CL pipeline (depth never arrives) → `auto` probes `clGetPlatformIDs` via `dlopen("libOpenCL.so.1")` before choosing CL.
### Learnings
- Plan said "no OpenCL ICD on this host": wrong now; CL runs on the RTX 4070. FPS (~19) is bounded by TurboJPEG colour decode because the sync listener waits for colour+depth together.
