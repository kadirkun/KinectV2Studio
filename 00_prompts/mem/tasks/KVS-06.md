# KVS-06 -- Recorder

## Spec
- `src/recorder.{h,cpp}` (contract C2.3): `Recorder(dir, calibration, deviceInfo, capacity)` creates DIR, writes
  `calibration.json` and `recording.json`, starts a writer thread. `push(FrameSet)` never blocks: a full queue drops the
  frame and counts it. Destructor drains the queue, joins, and rewrites `recording.json` with the final frame count.
- Files exactly per plan.md -> Recording format v1: `colour/NNNNNN.jpg` (1920x1080, q95), `depth/NNNNNN.png` and
  `ir/NNNNNN.png` (512x424 16-bit; depth mm raw, IR clamped 0..65535), `frames.csv` (`index,timestamp_ms,colour,depth,ir`).
- `timestamp_ms` = `FrameSet::timestampMs` (sensor clock, arbitrary epoch); `started` = UTC ISO 8601 (`...Z`).
- Refuses (throws `RecorderError`) a DIR that already holds `recording.json`, so nothing is overwritten.
- Sidebar Record/Stop button (only while streaming) -> `recordings/<YYYYmmdd-HHMMSS>/`; shows dir, frames written,
  dropped. `--record DIR` starts recording at the first frame set (calibration is known only once streaming).
- `recordings/` gitignored.

## Assumptions (checked)
- `KinectDevice::calibration()` is zero until streaming -> recorder is created on the first published FrameSet
  (kinect_device.h / viewer.md).
- FrameSet Mats are never written after publishing (frame_source.h), so queueing FrameSet copies is cheap and thread-safe.
- `cv::Mat::convertTo(CV_16U)` rounds and saturates (OpenCV saturate_cast) -> handles IR clamp and depth mm.
- OpenCV imgcodecs is already linked (CMakeLists.txt); `cv::FileStorage` writes JSON (used by calibration.cpp).
- Colour is BGRX or RGBX per `colourIsBgr` -> convert to BGR before `imwrite`.

## Proof Scenarios
1. C2.3 synthetic layout -- Given: 5 synthetic FrameSets (known depth incl. 0, IR > 65535, solid colour) / When: pushed
   into a Recorder that is then destroyed / Then: recording.json version 1, frames == written, serial/firmware/pipeline,
   started ends in Z; calibration.json loads bit-equal; frames.csv header + rows with timestamps and relative paths;
   every file exists with right size/type; depth px == mm; IR clamped to 65535; colour within JPEG error; written +
   dropped == pushed; a second Recorder on the same dir throws.
   `nix develop --command ctest --test-dir build -R recorder_test --output-on-failure` / Result: PASS
   (in the full run below: `100% tests passed out of 3`)
2. Build clean, all ctests pass, no warnings. / Result: PASS
   `nix develop --command bash -c 'cmake --build build && ctest --test-dir build --output-on-failure'` -> exit=0,
   no `warning:` lines from the compiler, `100% tests passed out of 3` (frame_convert, calibration, recorder).
3. Live `--record` / Result: PASS
   `nix develop --command timeout 60 ./build/kinect_viewer --record <ROOT>/00_prompts/mem/logs/rec-KVS-06 --screenshot <ROOT>/00_prompts/mem/logs/KVS-06-rec.png --frames 300`
   -> exit=0, `recording finished: .../rec-KVS-06 (126 frames, 0 dropped)`, clean device stop/close.
   recording.json `{version 1, serial 044154341047, firmware 4.0.3917.0, pipeline cl, frames 126, started 2026-11-15T13:49:09Z}`;
   frames.csv 127 lines (header + 126), colour/depth/ir 126 files each; timestamps 566984..571150 ms (~30 fps);
   calibration.json ir fx=fy=366.80, cx 259.39, cy 208.67; `file`: JPEG 1920x1080 3 comp, PNG 512x424 16-bit grey (depth, ir);
   screenshot: sidebar shows Stop button, `REC <dir>`, Frames 126, Dropped 0; all four panels live at 30.2 FPS.
4. Bad args / Result: PASS -- `./build/kinect_viewer --record` -> exit=2 (usage).
5. No device / Result: PASS -- `timeout 60 bwrap --dev-bind / / --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb ./build/kinect_viewer --record <ROOT>/00_prompts/mem/logs/kvs06-nodev --screenshot ... --frames 30`
   -> exit=0, `screenshot written`, recording dir not created.
- Not verified headlessly: clicking the sidebar Record button (no click injection). It sets the dir to
  `recordings/<YYYYmmdd-HHMMSS>` and goes through the same start path as `--record` (verified in 3); Stop = `recorder.reset()`.

## Report
### Summary
`Recorder` (bounded queue, capacity 16, one writer thread) writes recording format v1; the viewer records from launch with
`--record DIR` or via the sidebar Record/Stop button into `recordings/<YYYYmmdd-HHMMSS>/`, showing frames and dropped counts.
### Files Changed
- `src/recorder.{h,cpp}` -- new: Recorder, RecorderError
- `tests/recorder_test.cpp`, `CMakeLists.txt` -- `recorder` static lib + `recorder_test`
- `src/main.cpp` -- `--record DIR`, recorder lifecycle (started at the first frame set, so calibration is known)
- `src/viewer_ui.{h,cpp}` -- `RecordingStatus`; `draw` returns true when Record/Stop is clicked
- `.gitignore` -- `recordings/`
### Challenges & Resolutions
- Calibration is zero until streaming -> recording starts at the first frame set, not at launch.
- 00_prompts/mem/logs exists only in ROOT (gitignored) -> logs and live recordings go there by absolute path.
### Learnings
- Single writer thread keeps up with 30 fps live (JPEG q95 + 2 PNGs); ~0.9 MB per frame set (116 MB / 126 frames).
