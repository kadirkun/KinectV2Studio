# Recording

## Current State
`Recorder` writes frame sets to a directory in recording format v1 on its own writer thread. The UI thread pushes
each new `FrameSet`; a full queue (capacity 16) drops the frame and counts it, so the UI never blocks. Calibration and
device info are written up front; the destructor drains the queue and finalises `recording.json`.
`RecordingReader` is the synchronous reader: parses the files and decodes any frame with undistorted depth and
registered colour recomputed from `calibration.json`. `RecordingPlayer` is a `FrameSource` built on it that decodes
frames on its own thread, publishes each at its recorded timestamp and loops. `kvs_export` also uses the reader.

## Key Files
- `src/recorder.{h,cpp}` -- `Recorder`, `RecorderError`; static lib `recorder` (no GL, no device)
- `src/recording_reader.{h,cpp}` -- `RecordingReader`, `PlaybackError`; static lib `recording_reader` (no GL, no device)
- `src/recording_player.{h,cpp}` -- `RecordingPlayer`; static lib `recording_player` (links `recording_reader`)
- `src/calibration.{h,cpp}` -- `Calibration`, `calibration.json` read/write, `makeRegistration`; static lib `calibration`
- `src/frame_source.h` -- `FrameSource`, `FrameSet`, `DeviceInfo` (fields: see viewer.md)
- `tests/calibration_test.cpp` -- save/load round trip (exact floats), missing file/field leaves `cal` untouched
- `tests/recorder_test.cpp` -- synthetic 5-frame recording, checks layout and pixel values
- `tests/playback_test.cpp` -- records 5 synthetic frames 100 ms apart with `Recorder`, plays them: order, values,
  recomputed undistorted/registered, timing (~400 ms for frames 0..4), loop, FPS, rejected bad dirs

## Interfaces
Format v1 (`DIR/`):
```
recording.json    {version: 1, serial, firmware, pipeline, frames, started}  started = UTC ISO 8601 "YYYY-mm-ddTHH:MM:SSZ"
calibration.json  {ir: {fx, fy, cx, cy, k1, k2, k3, p1, p2}, colour: {libfreenect2 ColorCameraParams fields}}
frames.csv        header `index,timestamp_ms,colour,depth,ir`; paths relative to DIR
colour/NNNNNN.jpg 1920x1080 BGR JPEG q95
depth/NNNNNN.png  512x424 16-bit, mm, raw (distorted) depth, 0 = invalid (float mm rounded)
ir/NNNNNN.png     512x424 16-bit, raw IR clamped 0..65535
```
- `timestamp_ms` = `FrameSet::timestampMs`: sensor clock, arbitrary epoch, ms (only differences are meaningful).
- Undistorted depth and registered colour are not stored; recompute them from `calibration.json` (`makeRegistration`).

`Calibration` (calibration.h; contract C2.1):
- `struct Calibration { Freenect2Device::IrCameraParams ir; Freenect2Device::ColorCameraParams colour; }`, zero-init.
- `saveCalibration(path, cal)` -- writes `{ir: {fx, fy, cx, cy, k1, k2, k3, p1, p2}, colour: {fx, fy, cx, cy,
  shift_d, shift_m, mx_x3y0 .. mx_x0y0, my_x3y0 .. my_x0y0}}` (libfreenect2 field names, as doubles, exact float
  round trip) via `cv::FileStorage`; false on write failure.
- `loadCalibration(path, cal)` -- false and `cal` untouched on a missing/malformed file or any missing field.
- `makeRegistration(cal)` -- `libfreenect2::Registration` from the params; no device needed. IR intrinsics
  (`ir.fx/fy/cx/cy`) are the pinhole model of `undistorted`/`registered`.
- `FrameSource::calibration()` -- live device: read after streaming starts (all zero before); player: calibration.json.

`Recorder` (recorder.h):
- `Recorder(dir, cal, info, capacity = 16)` -- creates `colour/ depth/ ir/`, writes calibration.json, recording.json
  (frames 0) and the csv header, starts the writer. Throws `RecorderError` if anything can't be written or DIR already
  has `recording.json` (never overwrites).
- `push(FrameSet)` -- non-blocking; drops (counted) when the queue is full or after a write error.
- `written()`, `dropped()`, `error()` (first write error), `dir()`.
- `~Recorder()` -- writes all queued frames, rewrites recording.json with the final count, prints
  `recording finished: DIR (N frames, D dropped)` to stdout.

`RecordingReader` (recording_reader.h), synchronous, no thread:
- `explicit RecordingReader(dir)` -- reads recording.json (`version` must be int 1), calibration.json, frames.csv
  (exact header, >= 1 row, numeric timestamp, three paths); throws `PlaybackError` otherwise.
- `dir()`, `deviceInfo()` (the player's initial `info()`), `calibration()`, `frameCount()`, `timestampMs(i)`.
- `load(i)` -- decoded `FrameSet` (fields below, `id` 0); throws `PlaybackError` on an undecodable frame file.
  Not thread-safe (one shared `Registration`).

`RecordingPlayer` (recording_player.h), implements `FrameSource`, holds a `RecordingReader`:
- `explicit RecordingPlayer(dir)` -- constructs the reader (same `PlaybackError`s), starts the thread.
- `info()` -- Streaming, `playback = true`, `recording = dir`, `frameIndex` (0-based row shown), `frameCount`,
  serial/firmware/pipeline from recording.json, playback FPS (1 s window) in all three fps fields; Error + message
  if a frame file can't be decoded (playback stops).
- `latestFrames(out)` -- same semantics as `KinectDevice`. `calibration()` -- from calibration.json.
- Published `FrameSet`: colour CV_8UC4 BGRA (`colourIsBgr` true, alpha 255), depth/IR CV_32FC1 from the 16-bit
  PNGs, `undistorted`/`registered` from `Registration::apply`, `timestampMs` as recorded, fresh `id` per publish.

## Conventions
- Frame files are written before their csv row; the csv is flushed per row, so a crash leaves a consistent prefix
  (recording.json then still says frames 0: trust frames.csv).
- On a write error the recorder stops writing, drops the rest and reports `error()`; it never throws from the writer.

## Details
- Live: a single writer keeps up with 30 fps (JPEG q95 + two PNGs); ~0.9 MB per frame set (~28 MB/s).
- Queue memory: each queued FrameSet holds ~12 MB of Mats (colour RGBX 8 MB) -> capacity 16 = ~200 MB worst case.
- FileStorage has no 64-bit ints, so `frames` is an int (2^31 frames ~ 2 years at 30 fps).
- Playback timing: frame i is due at `start + (ts[i] - ts[0])` on the steady clock; after the last frame `start`
  advances by the recording length + 33 ms, so frame 0 follows one frame later. A timestamp below ts[0] plays at
  once; more than 1 s behind (stalled decode) resyncs `start` instead of rushing. Decoding happens before the wait;
  the wait is a condition variable on `stop_`, so the destructor returns within one decode (~20 ms).
- Registration on decoded files: `libfreenect2::Frame(w, h, 4, mat.data)` wraps the Mats without owning them;
  `apply` only touches `data`. Real recording at 30 fps plays back at 30.0 FPS on one thread.

## Related
- `mem/specs/viewer.md` -- `--record`, `--play`, sidebar Record/Stop and Playback, FrameSet fields
- `mem/specs/dataset-export.md` -- `kvs_export` reads recordings through `RecordingReader`

## Last Updated
2026-11-15 -- KVS-14
