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
   loadCalibration / Then: every field is bit-equal; load of a missing file, a file without `ir`, and malformed JSON
   returns false and leaves the struct untouched. / Result: PASS
   `nix develop --command ctest --test-dir build -R calibration_test --output-on-failure` -> exit=0, `100% tests passed out of 1`
2. makeRegistration works -- Given: plausible Kinect values / When: makeRegistration + apply on constant 1000 mm depth /
   Then: undistorted centre pixel == 1000 mm (`testRegistration` in calibration_test). / Result: PASS (same run as 1)
3. Build clean -- `nix develop --command bash -c 'cmake --build build && ctest --test-dir build --output-on-failure'`
   -> exit=0, no `warning:` lines in the log, `100% tests passed out of 2`. / Result: PASS
4. Live -- `nix develop --command timeout 60 ./build/kinect_viewer --screenshot 00_prompts/mem/logs/KVS-05-viewer.png --frames 120`
   -> exit=0, `screenshot written: ... (1487x919, window 1102x681)`; screenshot shows Colour/Depth/IR/Registered live,
   sidebar serial 044154341047, pipeline cl, FPS 18.9 on all streams; clean stop/close in the log. / Result: PASS

## Report
### Summary
Added `Calibration` (JSON save/load via cv::FileStorage, `makeRegistration`) and the `FrameSource` interface; `KinectDevice`
implements it, publishes its calibration after `start()`, and `FrameSet` now carries `undistorted` and `timestampMs`.
### Files Changed
- `src/calibration.{h,cpp}` -- new: struct, save/load (one field table drives both), makeRegistration
- `src/frame_source.h` -- new: `DeviceInfo`, `FrameSet` (moved from kinect_device.h, + undistorted, timestampMs), `FrameSource`
- `src/kinect_device.{h,cpp}` -- implements FrameSource; `calibration()`; registration via makeRegistration
- `src/viewer_ui.h` -- includes frame_source.h instead of kinect_device.h
- `tests/calibration_test.cpp`, `CMakeLists.txt` -- `calibration` static lib + `calibration_test`
### Challenges & Resolutions
- `cv::Exception` undeclared with only `<opencv2/core/persistence.hpp>` -> include `<opencv2/core.hpp>`.
### Learnings
- libfreenect2 `Frame::timestamp` is in 0.125 ms units (device clock), not 0.1 ms.