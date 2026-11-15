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

### Evidence (2026-11-15, this iteration)
1. PASS -- `grep -q "class FrameSource" src/frame_source.h && nix develop --command ctest --test-dir build -R playback_test --output-on-failure` -> `C2.2 exit=0`; verbose run:
   ```
   frame 0 -> 4: 385 ms (recorded 400 ms)
   playback fps: 12.2
   rejected as expected: .../missing is not a recording (no readable recording.json)
   rejected as expected: cannot read .../playback_test_..._bad/calibration.json
   rejected as expected: .../frames.csv has no frames
   rejected as expected: .../frames.csv: malformed row "0,x,a,b,c"
   rejected as expected: .../recording.json: unsupported version (expected 1)
   playback_test passed
   ```
2. PASS -- `./build/kinect_viewer --play /nonexistent; test $? -ne 0` -> `cannot play: /nonexistent is not a recording (no readable recording.json)`, `C2.4 exit=0` (player exit 1).
3. PASS -- `./build/kinect_viewer --play recordings/kvs07-live --record /tmp/kvs07-x` -> usage, `exit=2`.
4. PASS -- sensor present (`lsusb -d 045e:` -> `045e:02c4 Xbox NUI Sensor`).
   `timeout 60 ./build/kinect_viewer --record recordings/kvs07-live --screenshot ... --frames 200` -> exit 0,
   frames.csv 78 lines (77 frames), recording.json `frames: 77`, serial 044154341047, pipeline cl.
   `timeout 60 ./build/kinect_viewer --play recordings/kvs07-live --screenshot 00_prompts/mem/logs/kvs07-play-{30,150}.png --frames {30,150}` -> both exit 0.
   Screenshots (viewed, not committed): all four panels show the room, registered colour aligned with depth;
   sidebar "Playback", `recordings/kvs07-live`, recorded serial/firmware/pipeline; `Frame: 25 / 77` at 30 UI
   frames and `Frame: 7 / 77` at 150 (looped); FPS 30.0 at 150 frames (0.0 at 30: first 1 s window not done).
5. PASS -- clean configure + build: 0 warnings; `ctest` -> `100% tests passed out of 4` (frame_convert, calibration,
   recorder, playback). No-device: `bwrap ... --screenshot kvs07-nodev.png --frames 30` exit 0, screenshot shows
   "No Kinect v2 detected" in sidebar and all panels. Bad arg `--bogus` -> exit 2.

## Report
### Summary
`RecordingPlayer` plays a format v1 recording as a `FrameSource` (recomputing undistorted + registered from
calibration.json, real-time at recorded timestamps, looping); `kinect_viewer --play DIR` uses it and the sidebar
shows Playback with frame index/total.
### Files Changed
- `src/recording_player.{h,cpp}` -- new `RecordingPlayer`, `PlaybackError`; static lib `recording_player`
- `src/frame_source.h` -- `DeviceInfo` gains `playback`, `recording`, `frameIndex`, `frameCount`
- `src/main.cpp` -- `--play DIR` (opened before GLFW; exit 1 on error), `--play` + `--record` = usage error, UI uses `const FrameSource&`
- `src/viewer_ui.cpp` -- Playback sidebar block; Record button hidden during playback
- `tests/playback_test.cpp`, `CMakeLists.txt` -- new ctest
### Challenges & Resolutions
- FPS assert failed at first: the playback FPS is a 1 s window and two 5-frame passes took < 1 s -> test waits 300 ms more.
- `cv::FileStorage` logs an OpenCV ERROR line for a missing file -> check `is_regular_file` first.
### Learnings
- `libfreenect2::Frame(w, h, 4, mat.data)` wraps a cv::Mat without owning it, so `Registration::apply` works on decoded files.
