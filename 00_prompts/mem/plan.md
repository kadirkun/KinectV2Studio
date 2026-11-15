# Plan -- KinectV2Studio

## Overview
A C++ desktop app (GLFW + Dear ImGui) for the Kinect v2. Phase 1 (done) shows live colour, depth, IR and registered streams. Next: record sessions to disk and play them back, a 3D point cloud view, export of recordings to TUM RGB-D and Open3D/Redwood datasets, then a README, `docs/` and a `nix run` package.

## Architecture

### System Diagram
```
                 ┌──────────────┐  FrameSet + Calibration   ┌───────────────┐
  Kinect v2 ───▶ │ KinectDevice │──┐                     ┌─▶│ ViewerUi      │ 2D panels + sidebar
                 └──────────────┘  ├──▶ FrameSource ─────┤  ├───────────────┤
  recording/ ──▶ ┌──────────────┐  │    (interface)      └─▶│ PointCloudView│ 3D panel, PLY snapshot
     dir         │RecordingPlayer│─┘                        └───────────────┘
                 └──────────────┘            FrameSet ──▶ Recorder (writer thread) ──▶ recording/ dir
  recording/ dir ──▶ kvs_export (CLI) ──▶ TUM RGB-D dir | Open3D/Redwood dir
```

### Components
| Component | Responsibility | Files |
|-----------|---------------|-------|
| KinectDevice | libfreenect2 capture thread (Phase 1); adds undistorted depth, timestamps, calibration, depth-filter config | `src/kinect_device.*` |
| FrameSource | Interface shared by live device and playback: `info()`, `latestFrames()`, `calibration()` | `src/frame_source.h` |
| Calibration | IR + colour camera params, JSON save/load via `cv::FileStorage` (no new dep), `libfreenect2::Registration` from saved params | `src/calibration.*` |
| Recorder | Bounded queue + writer thread; writes the recording format below; counts dropped frames | `src/recorder.*` |
| RecordingPlayer | Reads a recording, recomputes undistorted/registered via Registration, plays at recorded timestamps, loops | `src/recording_player.*` |
| PointCloud | Pure: undistorted depth + registered colour + IR intrinsics → XYZRGB points; binary PLY writer | `src/point_cloud.*` |
| PointCloudView | OpenGL points rendered into an FBO shown as an ImGui panel; orbit camera | `src/point_cloud_view.*` |
| kvs_export | CLI converting a recording to TUM RGB-D or Open3D/Redwood | `tools/kvs_export.cpp`, `src/dataset_export.*` |

### Recording format (version 1)
```
DIR/
  recording.json    {version: 1, serial, firmware, pipeline, frames, started (ISO 8601)}
  calibration.json  {ir: {fx, fy, cx, cy, k1, k2, k3, p1, p2}, colour: {all libfreenect2 ColorCameraParams fields}}
  frames.csv        header `index,timestamp_ms,colour,depth,ir`; paths relative to DIR
  colour/000000.jpg 1920x1080 JPEG quality 95
  depth/000000.png  512x424 16-bit, mm, raw (distorted) depth, 0 = invalid
  ir/000000.png     512x424 16-bit, raw IR clamped to 0..65535
```
Undistorted depth and registered colour are not stored: playback and export recompute them from `calibration.json`.

### Data Flow
1. `KinectDevice` (or `RecordingPlayer`) publishes a `FrameSet` (colour, depth, undistorted, IR, registered, timestamp) and a `Calibration`.
2. The UI thread copies the latest `FrameSet` and draws the 2D panels and the point cloud.
3. While recording, the UI thread pushes each new `FrameSet` into the `Recorder` queue; the writer thread encodes and writes files. A full queue drops the frame and increments a visible counter. It never blocks the UI.
4. `kvs_export` reads a recording, rebuilds registration from `calibration.json` and writes the dataset layout.

## Behaviors
{behaviors: architecture, cpp}

## Technical Decisions
- **Decision:** store raw frames + calibration, recompute registration later -- **Rationale:** lossless, smaller, and one source of truth for both playback and every export format.
- **Decision:** `FrameSource` interface -- **Rationale:** two real implementations (device, player); lets everything after Phase 2 be tested without the sensor.
- **Decision:** JSON through `cv::FileStorage` -- **Rationale:** OpenCV is already linked; no new dependency.
- **Decision:** export as a separate CLI (`kvs_export`), not inside the GUI -- **Rationale:** scriptable, testable with ctest, and no merge conflicts with the point cloud UI.
- **Decision:** tests use synthetic recordings generated in the test itself -- **Rationale:** real recordings show the user's home. **Never commit real recordings or screenshots**; `recordings/` is gitignored.
- **Decision:** TUM depth = mm × 5 (factor 5000 per metre), colour = registered 512x424; Open3D depth = mm (scale 1000), colour = registered 512x424, `intrinsic.json` in Open3D `PinholeCameraIntrinsic` format -- **Rationale:** depth-aligned RGB-D is what both ecosystems expect.
- **Decision:** `nix run` packages Dear ImGui from a `fetchFromGitHub` of the same tag, passed as `FETCHCONTENT_SOURCE_DIR_IMGUI` -- **Rationale:** the Nix build sandbox has no network.
- (Phase 1) GLFW + Dear ImGui; the app takes its own screenshots (`--screenshot`); VA-API is disabled in-process (broken on this NVIDIA host); `auto` picks the OpenCL depth pipeline here, CPU when no ICD.

## Parallel Execution
- Phase 2 (Recording & Playback): first — the others need its calibration, `FrameSource` and recording format.
- Phase 3 (Point Cloud), Phase 4 (Dataset Export): both depend only on Phase 2 — run in parallel.
- Phase 5 (Docs & Packaging): depends on Phases 3 and 4.

## Hardware
The Kinect v2 is connected (serial 044154341047). Phases 2 and 3 verify live behaviour with the `kinect-run` skill. Everything else is verified with synthetic recordings and playback.

## Open Questions
- none

## Boundaries
- **In scope:** recording + playback, calibration export, point cloud view + PLY snapshot, depth filter settings, IR scaling fix, TUM RGB-D + Open3D/Redwood export, README + `docs/`, `nix run` package.
- **Out of scope:** CI, ROS bags, camera pose estimation / SLAM, multiple sensors, audio, body tracking, mesh reconstruction.
- **Future considerations:** more export formats (ROS bag, nerfstudio with poses), recording compression options.
