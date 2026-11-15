# Contracts

## Phase 2 -- Recording & Playback
requires: none
provides:
  - [C2.1] `src/calibration.h`: `struct Calibration { libfreenect2::Freenect2Device::IrCameraParams ir; libfreenect2::Freenect2Device::ColorCameraParams colour; }`, `bool saveCalibration(const std::string& path, const Calibration&)`, `bool loadCalibration(const std::string& path, Calibration&)`, `std::unique_ptr<libfreenect2::Registration> makeRegistration(const Calibration&)` {owner: KVS-05} {check: `nix develop --command ctest --test-dir build -R calibration_test --output-on-failure`}
  - [C2.2] `src/frame_source.h`: `class FrameSource { virtual DeviceInfo info() const = 0; virtual bool latestFrames(FrameSet&) const = 0; virtual Calibration calibration() const = 0; }`, implemented by `KinectDevice` and `RecordingPlayer`; `FrameSet` has `cv::Mat undistorted` (CV_32FC1, 512x424, mm) and `std::uint64_t timestampMs` {owner: KVS-07} {check: `grep -q "class FrameSource" src/frame_source.h && nix develop --command ctest --test-dir build -R playback_test --output-on-failure`}
  - [C2.3] Recording format v1 exactly as plan.md -> Recording format, written by `Recorder` (`src/recorder.h`) {owner: KVS-06} {check: `nix develop --command ctest --test-dir build -R recorder_test --output-on-failure`}
  - [C2.4] `kinect_viewer --record DIR` and `--play DIR` flags {owner: KVS-07} {check: `nix develop --command ./build/kinect_viewer --play /nonexistent; test $? -ne 0`}
deviations: none

## Phase 3 -- Point Cloud
requires: C2.1, C2.2
provides:
  - [C3.1] `src/point_cloud.h`: `struct PointCloud { std::vector<cv::Vec3f> xyz; std::vector<cv::Vec3b> rgb; }`, `PointCloud buildPointCloud(const cv::Mat& undistorted, const cv::Mat& registered, const Calibration&)`, `bool writePly(const std::string& path, const PointCloud&)` {owner: KVS-10} {check: `nix develop --command ctest --test-dir build -R point_cloud_test --output-on-failure`}
  - [C3.2] `kinect_viewer --ply FILE [--frames N]` writes a binary PLY of the current cloud and exits 0 {owner: KVS-11} {check: `nix develop --command ./build/kinect_viewer --help 2>&1 | grep -q -- --ply`}
deviations: none

## Phase 4 -- Dataset Export
requires: C2.1, C2.3
provides:
  - [C4.1] `kvs_export --format tum|open3d IN_DIR OUT_DIR`: exit 0 on success, exit 2 with usage on bad args, non-zero with a message on unreadable input {owner: KVS-14} {check: `nix develop --command ctest --test-dir build -R export_test --output-on-failure`}
  - [C4.2] Open3D output: `intrinsic.json` with `width`, `height`, column-major `intrinsic_matrix` from calibration IR intrinsics {owner: KVS-15} {check: `nix develop --command ctest --test-dir build -R export_test --output-on-failure`}
deviations: none

## Phase 5 -- Docs & Packaging
requires: C2.4, C3.2, C4.1
provides:
  - [C5.1] `nix build .#kinect-viewer` produces `bin/kinect_viewer` and `bin/kvs_export`; `nix run .` starts the viewer {owner: KVS-17} {check: `nix build .#kinect-viewer && test -x result/bin/kinect_viewer && test -x result/bin/kvs_export`}
  - [C5.2] `README.md` and `docs/` covering setup, usage, recording format, export formats, troubleshooting {owner: KVS-18} {check: `test -f README.md && ls docs/*.md`}
deviations: none
