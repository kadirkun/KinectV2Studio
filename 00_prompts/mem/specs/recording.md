# Recording

## Current State
`Recorder` writes frame sets to a directory in recording format v1 on its own writer thread. The UI thread pushes
each new `FrameSet`; a full queue (capacity 16) drops the frame and counts it, so the UI never blocks. Calibration and
device info are written up front; the destructor drains the queue and finalises `recording.json`. Playback
(`RecordingPlayer`, KVS-07) is not built yet.

## Key Files
- `src/recorder.{h,cpp}` -- `Recorder`, `RecorderError`; static lib `recorder` (no GL, no device)
- `src/calibration.{h,cpp}` -- `calibration.json` read/write (see viewer.md)
- `tests/recorder_test.cpp` -- synthetic 5-frame recording, checks layout and pixel values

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

`Recorder` (recorder.h):
- `Recorder(dir, cal, info, capacity = 16)` -- creates `colour/ depth/ ir/`, writes calibration.json, recording.json
  (frames 0) and the csv header, starts the writer. Throws `RecorderError` if anything can't be written or DIR already
  has `recording.json` (never overwrites).
- `push(FrameSet)` -- non-blocking; drops (counted) when the queue is full or after a write error.
- `written()`, `dropped()`, `error()` (first write error), `dir()`.
- `~Recorder()` -- writes all queued frames, rewrites recording.json with the final count, prints
  `recording finished: DIR (N frames, D dropped)` to stdout.

## Conventions
- Frame files are written before their csv row; the csv is flushed per row, so a crash leaves a consistent prefix
  (recording.json then still says frames 0: trust frames.csv).
- On a write error the recorder stops writing, drops the rest and reports `error()`; it never throws from the writer.

## Details
- Live: a single writer keeps up with 30 fps (JPEG q95 + two PNGs); ~0.9 MB per frame set (~28 MB/s).
- Queue memory: each queued FrameSet holds ~12 MB of Mats (colour RGBX 8 MB) -> capacity 16 = ~200 MB worst case.
- FileStorage has no 64-bit ints, so `frames` is an int (2^31 frames ~ 2 years at 30 fps).

## Related
- `mem/specs/viewer.md` -- `--record`, sidebar Record/Stop, FrameSet fields

## Last Updated
2026-11-15 -- KVS-06
