# KinectV2Studio

A small Linux desktop app for the Kinect v2 (Xbox One / Kinect for Windows v2) sensor, built on
[libfreenect2](https://github.com/OpenKinect/libfreenect2) 0.2.1, GLFW, Dear ImGui and OpenCV.

- **`kinect_viewer`** shows the live colour, depth, IR and registered (colour-on-depth) streams and a 3D point
  cloud, records sessions to disk, plays them back and saves point clouds as PLY.
- **`kvs_export`** converts a recording into a TUM RGB-D or Open3D/Redwood dataset.

libfreenect2 gives colour, IR and depth only: there is no audio, accelerometer or body tracking.

## Quick start

### 1. Hardware

- A Kinect v2 sensor with its power supply and USB adapter (the Xbox One sensor needs the Kinect adapter).
- A **USB 3** port. The sensor does not stream over USB 2.
- A GPU with OpenCL is optional: the depth pipeline falls back to the CPU.

### Debian / Ubuntu (.deb)

Packages for **Debian 12** and **Ubuntu 24.04** (amd64) are on the
[releases page](https://github.com/kadirkun/KinectV2Studio/releases). Pick the one for your system and install it with
apt, which pulls in the dependencies:

```sh
sudo apt install ./kinectv2studio_0.1.0-1.ubuntu24.04_amd64.deb
```

The package ships its own libfreenect2 build, the udev rules (no root needed) and a tmpfiles.d entry that raises the
usbfs buffer to 1000 MB at boot, so there is nothing else to set up: replug the sensor and run `kinect_viewer`.
To build the packages yourself (needs Docker): `packaging/deb/build.sh`, output in `dist/`.

### 2. NixOS module (udev rules + USB memory)

Without the udev rules only root can open the sensor, and with the kernel's default 16 MB usbfs buffer frames get
dropped. The flake has a NixOS module for both. Add this repository as a flake input of your system configuration,
then:

```nix
{ inputs, ... }:
{
  imports = [ inputs.kinectv2studio.nixosModules.kinectv2 ];
  hardware.kinectv2.enable = true;
  # optional: hardware.kinectv2.group = "plugdev";  # mode 0660 for this group instead of 0666 for everyone
  # optional: hardware.kinectv2.usbfsMemoryMB = 1000; # default
}
```

Rebuild and **reboot** (the usbfs size is a kernel parameter). Check it:

```sh
cat /sys/module/usbcore/parameters/usbfs_memory_mb   # 1000
lsusb -d 045e:                                       # the sensor shows up as 045e:02c4 or 045e:02d8
```

Not on NixOS? Install libfreenect2's `90-kinect2.rules` into `/etc/udev/rules.d/` and add
`usbcore.usbfs_memory_mb=1000` to the kernel command line. See [troubleshooting](docs/troubleshooting.md).

### 3. Run it

From a checkout of this repository:

```sh
nix run .
```

`nix build .#kinect-viewer` puts both binaries in `result/bin/` (`kinect_viewer`, `kvs_export`). Pass flags after
`--`, for example `nix run . -- --play recordings/20261115-120000`. All flags: [docs/usage.md](docs/usage.md).

### 4. Development build

Everything builds inside the flake's dev shell (CMake + Ninja; Dear ImGui is fetched by CMake on the first configure):

```sh
nix develop --command bash -c 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build && ctest --test-dir build --output-on-failure'
nix develop --command ./build/kinect_viewer
```

`nix develop .#cuda` gives a shell whose libfreenect2 has the CUDA depth pipeline (`--pipeline cuda`).

## Documentation

- [Usage](docs/usage.md) -- the viewer's UI, every flag of `kinect_viewer` and `kvs_export`
- [Recording format](docs/recording-format.md) -- what `--record` writes (format v1)
- [Export formats](docs/export-formats.md) -- TUM RGB-D and Open3D/Redwood output of `kvs_export`
- [Troubleshooting](docs/troubleshooting.md) -- no window (glibc / EGL), VA-API on NVIDIA, dropped frames, permissions
