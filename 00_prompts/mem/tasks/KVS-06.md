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
   `nix develop --command ctest --test-dir build -R recorder_test --output-on-failure`
2. Build clean, all ctests pass, no warnings.
3. Live `--record` -- `timeout 60 ./build/kinect_viewer --record 00_prompts/mem/logs/rec-KVS-06 --screenshot ... --frames 150`
   -> exit 0; frames.csv rows == colour/depth/ir file counts; dropped 0; calibration.json fx/fy non-zero; screenshot
   sidebar shows recording status.
4. Bad args -- `--record` without a value -> usage, exit 2.
5. No-device path still works (bwrap, memory.md) with `--record`: exits 0, no recording dir created.

## Report
