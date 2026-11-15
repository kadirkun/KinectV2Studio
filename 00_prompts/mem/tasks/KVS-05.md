# KVS-05 -- Calibration and FrameSource

## Spec
- `src/calibration.{h,cpp}` exactly per contract C2.1: `struct Calibration { IrCameraParams ir; ColorCameraParams colour; }`,
  `saveCalibration(path, cal)` / `loadCalibration(path, cal)` (JSON via `cv::FileStorage`, layout `{ir: {...}, colour: {...}}`
  with the libfreenect2 field names), `makeRegistration(cal)`.
- `src/frame_source.h`: `FrameSource` with `info()`, `latestFrames(FrameSet&)`, `calibration()`; `DeviceInfo` and `FrameSet`
  move here so `RecordingPlayer` (KVS-07) can implement it without including `kinect_device.h`.
- `FrameSet` gains `undistorted` (CV_32FC1 512x424 mm, from `Registration::apply`) and `timestampMs`.
- `KinectDevice : FrameSource`; `calibration()` returns the device params read after `start()` (zeroed before streaming).
- C2.2 is owned by KVS-07; this task creates the header and the `FrameSet` fields it names.

## Assumptions (checked)
- Param struct fields: IrCameraParams fx fy cx cy k1 k2 k3 p1 p2; ColorCameraParams fx fy cx cy shift_d shift_m + 10 mx_* + 10 my_*
  -- read from libfreenect2 0.2.1 `libfreenect2.hpp` in the dev shell.
- `Frame::timestamp` unit is 0.125 ms (`frame_listener.hpp:70`), so `timestampMs = depth->timestamp / 8` (device clock, not wall clock).
- `Registration::apply` already fills an `undistorted` Frame in `KinectDevice::run` (kinect_device.cpp) -- just copy it out.
- OpenCV writes floats with 9 significant digits, so a float -> JSON -> float round trip is exact (asserted by the test).

## Proof Scenarios
1. C2.1 round trip -- Given: a Calibration with distinct non-trivial values in every field / When: saveCalibration then
   loadCalibration / Then: every field is bit-equal; load of a missing file and of a file without `ir` returns false.
   `nix develop --command ctest --test-dir build -R calibration_test --output-on-failure` -> exit 0
2. makeRegistration works -- Given: a Calibration with plausible Kinect values / When: makeRegistration + apply on a
   synthetic constant depth / Then: undistorted has non-zero depth near the centre (in calibration_test).
3. Build clean -- full build + all ctests pass, no new warnings.
4. Live: `--screenshot` with the sensor still shows all four panels and FPS > 0 (FrameSource refactor did not break capture).

## Report
