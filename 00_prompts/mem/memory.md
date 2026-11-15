# Memory

## Techniques
- Build and test inside the flake: `nix develop --command bash -c '...'` (see behaviors/cpp.md).
- Check the no-device path with the Kinect plugged in: `nix develop --command timeout 60 bwrap --dev-bind / / --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb ./build/kinect_viewer --screenshot ... --frames 30` (libusb then sees 0 devices).

## Spec Index
_(none yet — KVS-04 adds mem/specs/viewer.md)_
