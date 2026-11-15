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
