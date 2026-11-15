# KVS-11 -- PointCloudView: 3D panel, orbit camera, Save PLY, --ply

## Spec
- New `src/point_cloud_view.{h,cpp}`: `PointCloudView` owns a VAO, two VBOs (xyz float3, rgb ubyte3 normalised),
  a shader program and an FBO (RGBA8 texture + depth renderbuffer, resized to the panel's framebuffer size).
  `upload(const PointCloud&)` fills the VBOs; `draw(pos, size)` draws a fixed ImGui window "3D" containing a
  control row (Reset view, Point size slider 1..10 px, Save PLY) and the FBO image; returns true when Save PLY
  was clicked.
- Camera: orbit around a target (default 2 m in front of the sensor). Left drag = orbit, right/middle drag = pan,
  wheel = zoom (when hovered). Reset restores the default. Display flips y and z (cloud is y down, z forward;
  GL is y up, looking down -z), so with yaw = pitch = 0 the view matches the 2D panels. The default view is
  slightly off-axis (yaw 20°, pitch 10°) so the 3D shape is visible at a glance.
- Layout: the four 2D panels keep a 2x2 grid in the left half of the content area; the 3D panel fills the right half
  at full height ("fifth panel" option of the task).
- `main` builds the cloud from every fresh FrameSet (`registered` converted to BGRX when `colourIsBgr == false`,
  calibration from the source) and uploads it. Save PLY writes `recordings/snapshots/<YYYYmmdd-HHMMSS>.ply`
  (creating dirs); the result/error is shown under the panel controls.
- `--ply FILE`: after `--frames N` frames, write the latest cloud to FILE, print `ply written: FILE (N points)`,
  exit 0. No cloud yet (no device / no frames) or a write error: message, exit 1. May be combined with
  `--screenshot` (both happen at frame N). Works with `--play`.

## Assumptions (checked)
1. GL 3.3 core functions (buffers, FBOs, shaders) are exported by the linked libGL/libOpenGL (glvnd) -- verified by
   the build linking with `GL_GLEXT_PROTOTYPES`.
2. `buildPointCloud` wants BGRX `registered`; KinectDevice sets `colourIsBgr = format != RGBX`, player always BGRX
   (`src/kinect_device.cpp:170`, `src/recording_player.cpp:107`).
3. `source.calibration()` is valid whenever a FrameSet exists (device reads params at start; player from json).
4. `recordings/` is gitignored (KVS-06), so snapshots there are never committed.

## Proof Scenarios
1. C3.2 contract check -- `nix develop --command ./build/kinect_viewer --help 2>&1 | grep -q -- --ply` exits 0.
2. Build + full ctest pass, no new warnings.
3. `--play SYNTH --ply out.ply --frames 30` (synthetic recording: plane at 1500 mm with a 2-row invalid band) ->
   exit 0; PLY header `binary_little_endian`, x y z red green blue; vertex count = valid undistorted pixels and the
   bounding box z ≈ 1.5 m (checked by a Python header/body parse).
4. No device (bwrap) `--ply x.ply --frames 30` -> exit 1 with a message, no file.
5. Live (sensor present): `--screenshot --frames 120` shows the 3D panel with a recognisable room off-axis; `--ply`
   live writes a non-empty cloud with z in 0.5..4.5 m.
6. `--play SYNTH --screenshot` shows the 3D panel with the plane; the 2D panels still render.
7. Interactive features (orbit/zoom/pan/reset/slider/Save PLY) -- `--hover` cannot drag; checked by code review of
   the input handling plus Save PLY path exercised via the same `savePly` function as `--ply`.

## Report
