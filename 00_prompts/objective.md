# Objective

Create a basic desktop app that shows the Kinect v2 (Xbox One) sensor's streams live.

## Context
- Linux (NixOS). The dev environment is `flake.nix`: libfreenect2 0.2.1 (OpenCL by default, optional CUDA shell), GLFW, OpenGL, OpenCV, CMake/Ninja, clang-tools.
- Sensor access needs the udev rules and `usbcore.usbfs_memory_mb=1000` from `nixosModules.kinectv2`; the usbfs setting is already active on this machine.
- `Protonect` (libfreenect2's demo) already exists in the dev shell; this app is our own viewer, not a wrapper around it.

## Constraints
- Must build and run from `nix develop`.
- libfreenect2 exposes colour, IR and depth (plus registration). It has no audio, accelerometer or body tracking.
