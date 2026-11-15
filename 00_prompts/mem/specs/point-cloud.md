# Point Cloud

## Current State
Static lib `point_cloud` turns a `FrameSet`'s undistorted depth + registered colour into coloured 3D points and
writes them as binary PLY (pure CPU, no GL, no device). `PointCloudView` (in `kinect_viewer`) draws the latest cloud
as GL points into an FBO shown in the "3D" ImGui panel, with an orbit camera, Reset view, point size and Save PLY.
`main` rebuilds the cloud from every fresh FrameSet, live or `--play`.

## Key Files
- `src/point_cloud.{h,cpp}` -- `PointCloud`, `buildPointCloud`, `writePly`; lib `point_cloud` (links `calibration`)
- `src/point_cloud_view.{h,cpp}` -- `PointCloudView`: shader, VAO + 2 VBOs (xyz float3, rgb ubyte3 normalised), FBO (RGBA8 texture + depth24 renderbuffer, resized to the panel's framebuffer pixels), camera, input
- `src/main.cpp` -- `cloudOf(frames, cal)` (RGBX -> BGRX, empty until calibration fx > 0), `savePly` (creates parent dirs), `--ply`
- `tests/point_cloud_test.cpp` -- synthetic 1500 mm plane (invalid row, NaN, unmapped colour), PLY bytes, write failure

## Interfaces
Contract C3.1:
- `struct PointCloud { std::vector<cv::Vec3f> xyz; std::vector<cv::Vec3b> rgb; }` -- xyz metres, rgb R,G,B, same length.
- `buildPointCloud(undistorted, registered, cal)` -- undistorted CV_32FC1 mm (0 = invalid), registered CV_8UC4
  **BGRX**, same size (CV_Assert). Skips depth `<= 0` or non-finite; unmapped colour (0) keeps the point, black.
  Points are in row-major pixel order.
- `writePly(path, cloud)` -- `format binary_little_endian 1.0`, `element vertex N`, `property float x y z`,
  `property uchar red green blue`, 15 bytes/vertex; false if the file can't be opened or written.

Contract C3.2: `kinect_viewer --ply FILE [--frames N]` -- after N frames writes the current cloud, prints
`ply written: FILE (N points)`, exit 0; no cloud yet (no device/frames) or write error -> message, exit 1, no file.
Combines with `--screenshot` (both at frame N) and `--play`.

`PointCloudView` (needs a current GL 3.3 context for its lifetime; declared after `ImGuiSession` in main):
- `upload(const PointCloud&)` -- replaces the VBO contents (GL_STREAM_DRAW).
- `bool draw(pos, size, message)` -- fixed window "3D": Reset view, Save PLY, point size slider (1..10 px), optional
  message line (last save result), then the view. Returns true when Save PLY was clicked; main then writes
  `recordings/snapshots/<YYYYmmdd-HHMMSS>.ply` (second resolution: two saves in one second overwrite).

## Conventions
- GL 3.3 functions come from `GL_GLEXT_PROTOTYPES` + `GLFW_INCLUDE_GLEXT` (glvnd libOpenGL exports them); no loader.
- `render` binds its FBO, sets its viewport, depth test on, then restores framebuffer 0, program 0, VAO 0, depth test
  off. It runs while ImGui builds the frame; ImGui's backend sets its own state at `RenderDrawData`.
- Callers with `FrameSet::colourIsBgr == false` (RGBX) convert `registered` to BGRX first.
- Little-endian host enforced by `static_assert` in point_cloud.cpp (native floats are written as-is).

## Details
- Back-projection = libfreenect2 `Registration::getPointXYZ`: `z = d/1000`, `x = (c + 0.5 - ir.cx) * z / ir.fx`,
  `y = (r + 0.5 - ir.cy) * z / ir.fy`. Axes follow the image: x right, y down, z forward. Kinect images are
  mirrored by libfreenect2, so the cloud is too; a viewer flips axes for display, not here.
- View camera: model matrix diag(1, -1, -1) maps cloud axes to GL (y up, looking down -z), so yaw = pitch = 0 matches
  the 2D panels. Orbit around a target (default (0, 0, -2), i.e. 2 m ahead) at distance 3 m; default yaw 0.35 rad,
  pitch 0.17 rad so depth is visible. Left drag orbits (pitch clamped ±1.55), right/middle drag pans in the view
  plane (scaled by distance), wheel zooms (×0.9 per notch, 0.1..20 m). Perspective FOV 1 rad vertical, near 0.05, far 50.
  FBO image is shown with flipped v (GL bottom-up).
- Depth filter (sidebar Min/Max, `--depth-range`; see viewer.md) is applied by libfreenect2 to `undistorted`, so it
  crops the cloud with no cloud-side code. Playback has no filter: the cloud shows everything recorded.
- Synthetic check: a 1500 mm plane with 2 invalid rows and zero distortion plays back to 216064 points, bbox
  x -1.053..1.044, y -0.840..0.895, z 1.5 (KVS-11).

## Related
- `mem/specs/recording.md` -- Calibration (IR intrinsics), FrameSet undistorted/registered
- `mem/specs/viewer.md` -- FrameSource, UI

## Last Updated
2026-11-15 -- KVS-13
