<!-- project: KVS -->
# Todo

## Phase 1 -- Kinect Viewer {branch: feature/kinect-viewer} {skills: kinect-run}
- [x] [KVS-01] App shell: root CMakeLists.txt (C++17, Ninja, FetchContent Dear ImGui pinned tag, links GLFW/OpenGL/OpenCV/libfreenect2), GLFW+ImGui window with Colour/Depth/IR/Registered panels and a sidebar, `frame_convert` (depth→colormap RGBA, IR→greyscale, depth-at-pixel) with an assert-based ctest, "No Kinect v2 detected" state, `--screenshot FILE --frames N` flag {size: L}
- [x] [KVS-02] Capture: `KinectDevice` on its own thread (libfreenect2, `--pipeline cpu|gl|cl|cuda`, default CL→CPU fallback) publishing latest colour/depth/IR frames; panels show live frames; sidebar shows serial, firmware, pipeline in use and per-stream FPS; clean shutdown on window close {size: M} {depends: KVS-01}
- [ ] [KVS-03] Registered colour+depth panel via libfreenect2 `Registration::apply`, and hover readout over the depth panel showing x, y and depth in mm (0 = invalid shown as "—") {size: M} {depends: KVS-02}
- [ ] [KVS-04] Spec: create mem/specs/viewer.md (build/run commands, file layout, threading model, CLI flags, conversions) and list it in memory.md Spec Index {size: S} {depends: KVS-03}
- [ ] [KVS-R1] Phase Review: clean build + `ctest` pass in `nix develop`; without the sensor the app opens, shows "No Kinect v2 detected" and `--screenshot` exits 0; with the sensor (kinect-run skill) all four panels show live images in the screenshot, sidebar shows serial/firmware/pipeline and FPS > 0 for colour and depth, depth hover reports a plausible mm value, closing the window exits within 2 s with no libfreenect2 errors {size: L} {type: review}
