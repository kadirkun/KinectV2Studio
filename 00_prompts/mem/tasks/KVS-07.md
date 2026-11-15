# KVS-07 -- Playback: RecordingPlayer, --play DIR, sidebar Playback

## Spec
- `RecordingPlayer : FrameSource` (`src/recording_player.{h,cpp}`, static lib, no GL) opens a format v1 recording:
  `recording.json` (version must be 1), `calibration.json`, `frames.csv` (at least one row). Anything missing or
  malformed throws `PlaybackError` from the constructor.
- A playback thread decodes each frame (colour JPEG -> BGRX, depth/IR 16-bit PNG -> CV_32FC1), recomputes
  `undistorted` + `registered` with `makeRegistration(calibration)` and publishes it at its recorded timestamp
  (relative to the first row), then loops to frame 0. A frame that can't be read sets status Error.
- `info()`: status Streaming, serial/firmware/pipeline from recording.json, plus new `DeviceInfo` fields
  `playback`, `recording` (dir), `frameIndex`, `frameCount`; playback FPS in the fps fields.
- `kinect_viewer --play DIR`: uses the player instead of the device; a bad DIR prints the reason and exits 1 before
  any window opens. `--play` with `--record` is a usage error (exit 2).
- Sidebar in playback: "Playback", recording dir, serial/firmware/pipeline, "Frame: i / n" (1-based), FPS; no
  Record button.

## Assumptions (checked)
1. `Registration::apply` only reads `data` of the colour/depth frames (no format/owner needed): `KinectDevice` passes
   libfreenect2 frames of 4 bytes/px; a `libfreenect2::Frame(w, h, 4, data)` wraps external memory without owning
   it (header `frame_listener.hpp`: "data_ ... if NULL, allocates"). Verified by the ctest output (undistorted
   centre pixel equals the recorded depth, registered has mapped pixels).
2. Recorder writes colour as 3-channel BGR JPEG, depth/IR 16-bit PNG (recorder.cpp `writeFrame`, recorder_test).
3. `frames.csv` is the source of truth for frame count (recording.md: recording.json may say 0 after a crash).
4. `--play /nonexistent` must exit non-zero without a sensor or display (contract C2.4 check runs without timeout):
   so the player is built before `glfwInit`.
5. Playback of a playback-sourced recording makes no sense (timestamps jump at the loop): `--record` + `--play`
   rejected; sidebar Record button hidden during playback.

## Proof Scenarios
1. C2.2 contract check -- Given: synthetic 5-frame recording written by `Recorder` (100 ms apart) / When:
   `RecordingPlayer` plays it / Then: frames arrive in order with the recorded depth values, undistorted CV_32FC1
   512x424 with the centre pixel = recorded depth, registered CV_8UC4 with mapped pixels, frame 0 -> 4 takes
   ~400 ms (350..1500), then loops back to 0; info shows playback, frameCount 5, serial from recording.json; bad
   dirs (missing, no csv rows, bad version) throw PlaybackError.
   `grep -q "class FrameSource" src/frame_source.h && nix develop --command ctest --test-dir build -R playback_test --output-on-failure`
2. C2.4 contract check -- `nix develop --command ./build/kinect_viewer --play /nonexistent; test $? -ne 0`, prints a reason.
3. `--play DIR --record X` -> usage, exit 2.
4. Live: record ~3 s from the sensor with `--record`, then `--play` it with `--screenshot` -> all four panels show
   images, sidebar shows "Playback" and "Frame: i / n"; two screenshots at different `--frames` show different
   frame indices (it moves). If the sensor is absent: same with a synthetic recording.
5. Regression: full ctest passes; no-device and bad-arg paths unchanged.

## Report
