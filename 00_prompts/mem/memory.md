# Memory

## Techniques
- Build and test inside the flake: `nix develop --command bash -c '...'` (see behaviors/cpp.md).
- Check the no-device path with the Kinect plugged in: `nix develop --command timeout 60 bwrap --dev-bind / / --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb ./build/kinect_viewer --screenshot ... --frames 30` (libusb then sees 0 devices).
- Check the no-OpenCL path on this (CL-capable) host: prefix the run with `env OCL_ICD_VENDORS=<empty dir>`; `auto` then picks the cpu pipeline.
- libfreenect2's VA-API colour decoder is broken on this NVIDIA host (no colour frames, exit segfault); `KinectDevice` forces TurboJPEG by overriding `LIBVA_DRIVER_NAME`. Raw `Protonect` needs `env LIBVA_DRIVER_NAME=bogus` for the same reason. The one `[Error] vaInitialize` log line at startup is expected.
- Check the depth hover readout headlessly: add `--hover X Y` to a `--screenshot` run. X Y are **window** coordinates, not screenshot pixels (here window 1102x681 vs framebuffer 1487x919; the "screenshot written" line prints both).

## Spec Index
- mem/specs/viewer.md -- kinect_viewer: build/run, CLI flags, KinectDevice threading, frame_convert, UI layout
- mem/specs/recording.md -- recording format v1, Calibration (calibration.json, makeRegistration), Recorder (queue, writer thread, drop counting), RecordingReader (sync decode), RecordingPlayer (playback timing, loop)
- mem/specs/point-cloud.md -- buildPointCloud (pinhole on IR intrinsics, BGRX input), binary PLY writer, PointCloudView (3D panel, orbit camera, FBO), --ply, Save PLY
- mem/specs/dataset-export.md -- kvs_export CLI, exit codes, TUM RGB-D layout (depth ×5, timestamps, intrinsics.txt), Open3D/Redwood layout (intrinsic.json)
