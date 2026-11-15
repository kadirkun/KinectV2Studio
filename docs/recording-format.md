# Recording format (version 1)

What `kinect_viewer --record DIR` (or the Record button) writes. `kinect_viewer --play DIR` and `kvs_export` read it.

```
DIR/
  recording.json    {version: 1, serial, firmware, pipeline, frames, started}
  calibration.json  IR + colour camera parameters of the sensor that recorded it
  frames.csv        one row per frame set
  colour/000000.jpg 1920x1080 colour, JPEG quality 95
  depth/000000.png  512x424 16-bit depth in mm, raw (distorted), 0 = invalid
  ir/000000.png     512x424 16-bit IR, raw values clamped to 0..65535
```

Raw frames plus calibration are stored; the undistorted depth and the registered (colour-on-depth) image are **not**.
Playback and export recompute them from `calibration.json` with libfreenect2's `Registration`, so no sensor is
needed to use a recording.

## recording.json

| Field | Meaning |
|---|---|
| `version` | `1` (an integer; readers reject anything else) |
| `serial`, `firmware` | Of the recording sensor |
| `pipeline` | Depth pipeline used while recording (`cpu`, `gl`, `cl`, `cuda`) |
| `frames` | Number of frame sets, written when recording stops |
| `started` | Start time, UTC, ISO 8601 `YYYY-mm-ddTHH:MM:SSZ` |

If the app crashes while recording, `frames` stays `0` but every row in `frames.csv` is complete (each frame's files
are written before its row): trust `frames.csv`.

## calibration.json

```
{ ir:     { fx, fy, cx, cy, k1, k2, k3, p1, p2 },
  colour: { fx, fy, cx, cy, shift_d, shift_m, mx_x3y0 ... mx_x0y0, my_x3y0 ... my_x0y0 } }
```

Field names are libfreenect2's `Freenect2Device::IrCameraParams` and `ColorCameraParams`; values are stored as doubles
and round-trip exactly. The IR intrinsics (`ir.fx`, `fy`, `cx`, `cy`) are the pinhole model of the undistorted depth
and registered images, which is what both export formats use.

## frames.csv

```
index,timestamp_ms,colour,depth,ir
0,123456,colour/000000.jpg,depth/000000.png,ir/000000.png
```

- `index`: 0, 1, 2, ...; the files are named by it (6 digits).
- `timestamp_ms`: the sensor's depth timestamp in milliseconds. The sensor clock has an arbitrary start, so only
  differences between frames mean anything. Playback uses them for its timing.
- Paths are relative to DIR.

## Size

About 0.9 MB per frame set, about 28 MB/s at 30 fps. Frames the disk can't keep up with are dropped (counted in the
sidebar, and in the `recording finished: DIR (N frames, D dropped)` line printed when recording stops).

Recordings show whatever the sensor saw: keep them out of version control (`recordings/` is in `.gitignore`).
