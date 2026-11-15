# KVS-10 -- `src/point_cloud.{h,cpp}`: buildPointCloud + writePly + ctest

## Spec
- Contract C3.1 exactly: `struct PointCloud { std::vector<cv::Vec3f> xyz; std::vector<cv::Vec3b> rgb; }`,
  `PointCloud buildPointCloud(const cv::Mat& undistorted, const cv::Mat& registered, const Calibration&)`,
  `bool writePly(const std::string& path, const PointCloud&)`.
- Projection matches libfreenect2 `Registration::getPointXYZ`: `z = d/1000`, `x = (c + 0.5 - cx) * z / fx`,
  `y = (r + 0.5 - cy) * z / fy` (metres, IR intrinsics, camera frame: x right, y down, z forward as the image is).
- Invalid depth (`<= 0` or non-finite) is skipped. Unmapped colour (registered 0) keeps the point, colour black.
- `registered` is BGRX (what both FrameSources publish with `colourIsBgr`); `rgb` holds R, G, B. A caller with
  RGBX colour converts first.
- PLY: `binary_little_endian 1.0`, `element vertex N`, `property float x/y/z`, `property uchar red/green/blue`,
  15 bytes per vertex. False if the file can't be written.

## Assumptions (checked)
- `undistorted` is CV_32FC1 512x424 mm, 0 = invalid -- `src/frame_source.h` FrameSet comment. OK.
- `registered` is CV_8UC4 BGRX/BGRA from both sources -- `recording_player.cpp:107` sets `colourIsBgr = true`;
  `kinect_device.cpp:170` may be RGBX for some decoders, hence the caller-converts rule above.
- IR intrinsics are the pinhole model of `undistorted` -- `mem/specs/recording.md` (makeRegistration). OK.
- Host is little-endian (x86_64); writePly writes native floats, guarded by a compile-time check.

## Proof Scenarios
Scenarios 1-3 are `testPlane`, `testPly`, `testWriteFailure` in `tests/point_cloud_test.cpp`; scenario 4 runs them.
1. Plane at known depth -- Given: undistorted all 1500 mm except a row of zeros and a NaN, registered BGR (10,20,30)
   with one unmapped pixel / When: buildPointCloud / Then: count = 512*424 - invalid, every z = 1.5, x/y at sampled
   pixels equal the pinhole formula, rgb = (30,20,10), unmapped pixel black / Result: PASS (via scenario 4)
   Red-green: swapping to `colour[c][0], [1], [2]` -> `Assertion 'cloud.rgb[i] == cv::Vec3b(30, 20, 10)' failed`,
   `0% tests passed, 1 tests failed out of 1` (exit 8); restored -> `100% tests passed out of 5` (exit 0).
2. Binary PLY -- Given: that cloud / When: writePly then read back / Then: header is binary_little_endian with
   x y z red green blue and N vertices, file size = header + 15*N, first vertex bytes equal cloud[0] / Result: PASS (via 4)
3. Write failure -- Given: path in a missing dir / When: writePly / Then: returns false / Result: PASS (via 4)
4. Contract C3.1 check -- Result: PASS
   `nix develop --command ctest --test-dir build -R point_cloud_test --output-on-failure`
   `1/1 Test #5: point_cloud_test ................. Passed 0.04 sec` / `100% tests passed out of 1`
   Full suite (`cmake --build build && ctest --test-dir build --output-on-failure`): `100% tests passed out of 5`, exit 0;
   build log has no compiler warnings.

## Report
### Summary
Added static lib `point_cloud` (`buildPointCloud`, `writePly`) matching contract C3.1, plus `point_cloud_test`.
### Files Changed
- `src/point_cloud.{h,cpp}` -- PointCloud, pinhole back-projection (libfreenect2 getPointXYZ convention), binary PLY
- `tests/point_cloud_test.cpp` -- synthetic 1500 mm plane, PLY layout, write failure
- `CMakeLists.txt` -- `point_cloud` lib + `point_cloud_test`
### Challenges & Resolutions
- Contract signature has no colour-order flag, but `KinectDevice` can publish RGBX -> input is defined as BGRX; KVS-11
  converts RGBX (`!colourIsBgr`) before calling.
### Learnings
- none cross-cutting
