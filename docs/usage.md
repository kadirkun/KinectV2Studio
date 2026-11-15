# Usage

Two programs: `kinect_viewer` (the GUI) and `kvs_export` (a command-line dataset exporter). With `nix run .` you
get the viewer; `nix build .#kinect-viewer` gives both in `result/bin/`; in a dev build they are in `build/`.
The examples below use the dev build (`nix develop --command ./build/...`); with the package, use
`result/bin/kinect_viewer` or `nix run . -- FLAGS` instead.

## kinect_viewer

### The window

- **Sidebar** (left): device status, serial, firmware, depth pipeline, per-stream FPS. While streaming from the sensor
  it also has the **Record** / **Stop** button and the **depth filter** (Min/Max depth in metres, Bilateral and
  Edge-aware filters). Changing the filter restarts the stream once; that is expected.
- **2D panels**: Colour (1920x1080), Depth (512x424, colour map 0.5 m blue to 4.5 m red, black = no reading),
  IR (greyscale) and Registered (colour mapped onto the depth image; black = no colour for that pixel). Hover the
  Depth panel to read the distance in mm under the mouse.
- **3D panel**: the point cloud of the current frame. Left drag orbits, right or middle drag pans, the wheel zooms.
  **Reset view** goes back to the default camera, the slider sets the point size, **Save PLY** writes
  `recordings/snapshots/<YYYYmmdd-HHMMSS>.ply` (relative to the current directory).

Without a sensor the window still opens and says "No Kinect v2 detected".

**Record** writes to `recordings/<YYYYmmdd-HHMMSS>/` (local time, relative to the current directory) until you press
**Stop** or close the window. The format is in [recording-format.md](recording-format.md). Recording runs on its own
thread; if the disk can't keep up, frames are dropped and counted in the sidebar rather than slowing the viewer.

### Flags

```
usage: kinect_viewer [--pipeline cpu|gl|cl|cuda] [--screenshot FILE.png] [--ply FILE.ply] [--frames N] [--hover X Y] [--depth-range MIN MAX] [--record DIR | --play DIR]
```

| Flag | Meaning |
|---|---|
| `--pipeline cpu\|gl\|cl\|cuda` | Depth decoding pipeline. Default: `cl` if an OpenCL platform is installed, else `cpu`. `gl` uses OpenGL. `cuda` only works with the CUDA build (`nix develop .#cuda`). |
| `--screenshot FILE` | Render N frames (`--frames`), save the window to FILE (PNG/JPEG by extension), print `screenshot written: FILE (...)` and exit 0. Exit 1 if the file can't be written. |
| `--ply FILE` | Render N frames, write the current point cloud to FILE as binary PLY, print `ply written: FILE (N points)` and exit 0. Exit 1 if there is no cloud yet (no sensor, no frames) or the write fails. Can be combined with `--screenshot` and `--play`. |
| `--frames N` | Frames to render before `--screenshot` / `--ply`; 1..100000, default 60. With the live sensor, start-up takes a few seconds: use about 200. |
| `--hover X Y` | Hold the mouse at window coordinates X Y every frame (window, not framebuffer pixels; they differ on HiDPI screens). Used with `--screenshot` to check the depth readout without a mouse. |
| `--depth-range MIN MAX` | Initial depth clipping in metres, `0.1 <= MIN < MAX <= 8`; default `0.5 4.5`. The sidebar can change it later. Not allowed with `--play`. |
| `--record DIR` | Record from the first frame until the app exits, into DIR. Exit 1 if DIR can't be written or already contains a recording (nothing is ever overwritten). Without a sensor nothing is recorded. |
| `--play DIR` | Play the recording in DIR instead of the sensor, at its recorded timing, looping. A bad DIR prints `cannot play: <reason>` and exits 1 before any window opens. Not allowed with `--record`. |

Bad arguments (including `--help`) print the usage above to stderr and exit 2.

Examples:

```sh
# record a session, then play it back
nix develop --command ./build/kinect_viewer --record recordings/desk
nix develop --command ./build/kinect_viewer --play recordings/desk

# save the point cloud of frame 200 of the live sensor without touching the UI
nix develop --command ./build/kinect_viewer --ply recordings/cloud.ply --frames 200

# force the CPU depth pipeline and clip depth to 0.5..2 m
nix develop --command ./build/kinect_viewer --pipeline cpu --depth-range 0.5 2
```

Playback shows "Playback", the recording directory, `Frame: i / n` and the recorded device info in the sidebar.
The depth filter does not apply in playback: recordings hold raw depth (see [recording-format.md](recording-format.md)).

## kvs_export

```
usage: kvs_export --format tum|open3d IN_DIR OUT_DIR
```

| Argument | Meaning |
|---|---|
| `--format tum` | TUM RGB-D layout, see [export-formats.md](export-formats.md#tum-rgb-d) |
| `--format open3d` | Open3D/Redwood layout, see [export-formats.md](export-formats.md#open3d-and-redwood) |
| `IN_DIR` | A recording written by `kinect_viewer --record` (or the Record button) |
| `OUT_DIR` | Created; it must not exist or must be an empty directory |
| `--help`, `-h` | Print the usage to stdout and exit 0 |

Exit codes:
- `0`: prints `exported N frames to OUT_DIR (tum|open3d)`.
- `2`: bad arguments (missing or unknown `--format`, unknown option, not exactly two directories); usage on stderr.
- `1`: `kvs_export: <message>`: the recording can't be read, OUT_DIR is not empty, the timestamps are not strictly
  increasing (TUM only), or a file can't be written.

Example:

```sh
nix develop --command ./build/kvs_export --format tum recordings/desk recordings/desk-tum
nix develop --command ./build/kvs_export --format open3d recordings/desk recordings/desk-open3d
```

The packaged binary is `result/bin/kvs_export` after `nix build .#kinect-viewer`.
