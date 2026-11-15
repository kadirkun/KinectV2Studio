# Point Cloud

## Current State
Static lib `point_cloud` turns a `FrameSet`'s undistorted depth + registered colour into coloured 3D points and
writes them as binary PLY. Pure CPU code: no GL, no device. The 3D view (`PointCloudView`, KVS-11) is not built yet.

## Key Files
- `src/point_cloud.{h,cpp}` -- `PointCloud`, `buildPointCloud`, `writePly`; lib `point_cloud` (links `calibration`)
- `tests/point_cloud_test.cpp` -- synthetic 1500 mm plane (invalid row, NaN, unmapped colour), PLY bytes, write failure

## Interfaces
Contract C3.1:
- `struct PointCloud { std::vector<cv::Vec3f> xyz; std::vector<cv::Vec3b> rgb; }` -- xyz metres, rgb R,G,B, same length.
- `buildPointCloud(undistorted, registered, cal)` -- undistorted CV_32FC1 mm (0 = invalid), registered CV_8UC4
  **BGRX**, same size (CV_Assert). Skips depth `<= 0` or non-finite; unmapped colour (0) keeps the point, black.
  Points are in row-major pixel order.
- `writePly(path, cloud)` -- `format binary_little_endian 1.0`, `element vertex N`, `property float x y z`,
  `property uchar red green blue`, 15 bytes/vertex; false if the file can't be opened or written.

## Conventions
- Callers with `FrameSet::colourIsBgr == false` (RGBX) convert `registered` to BGRX first.
- Little-endian host enforced by `static_assert` in point_cloud.cpp (native floats are written as-is).

## Details
- Back-projection = libfreenect2 `Registration::getPointXYZ`: `z = d/1000`, `x = (c + 0.5 - ir.cx) * z / ir.fx`,
  `y = (r + 0.5 - ir.cy) * z / ir.fy`. Axes follow the image: x right, y down, z forward. Kinect images are
  mirrored by libfreenect2, so the cloud is too; a viewer flips axes for display, not here.

## Related
- `mem/specs/recording.md` -- Calibration (IR intrinsics), FrameSet undistorted/registered
- `mem/specs/viewer.md` -- FrameSource, UI

## Last Updated
2026-11-15 -- KVS-10
