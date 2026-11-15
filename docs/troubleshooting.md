# Troubleshooting

First check the sensor is on USB and powered:

```sh
nix develop --command lsusb -d 045e:
```

The Kinect v2 shows up as `045e:02c4` or `045e:02d8` (plus `045e:02d9`, its hub). No such line: check the power
supply, the adapter and the cable. libfreenect2's own demo is a useful second opinion:
`nix develop --command env LIBVA_DRIVER_NAME=bogus Protonect cpu -frames 100` (see VA-API below for the
`LIBVA_DRIVER_NAME`).

## No window: `EGL: Failed to get EGL display` (glibc mismatch)

Symptom: the viewer (and `Protonect`) exit at once with `GLFW error 65542 EGL: Failed to get EGL display` or
`Failed to create opengl window`.

Cause: on NixOS the OpenGL driver comes from the host (`/run/opengl-driver`), built against the host's glibc. If the
flake's nixpkgs is older than the host system, the program's glibc is older than the one the driver needs, the driver
can't load, and libglvnd finds no EGL/GLX vendor. A link error such as `undefined reference to sqrtf@GLIBC_2.43` is
the same problem. Compare:

```sh
nix develop --command ldd --version | head -1   # the flake's glibc
ldd --version | head -1                         # the host's glibc
```

Fix: make the flake's nixpkgs at least as new as the system's, then rebuild:

```sh
nix flake update nixpkgs
```

(Other options: run through a nixGL-style wrapper, or use software rendering with Mesa's llvmpipe.)

## VA-API on NVIDIA: no colour stream, crash on exit

libfreenect2 decodes the colour stream with VA-API when it can. On NVIDIA hosts the VA-API path yields no colour
frames and crashes on exit. `kinect_viewer` therefore disables VA-API in-process (it sets `LIBVA_DRIVER_NAME` to an
invalid value) and decodes with TurboJPEG. Because of that, **one** `[Error] ... vaInitialize ...` line at startup is
expected and harmless.

Other libfreenect2 programs, such as `Protonect`, need it set by hand:

```sh
nix develop --command env LIBVA_DRIVER_NAME=bogus Protonect cl
```

## Dropped frames, `packets were lost`, low FPS (usbfs memory, USB 3)

The sensor streams colour and depth over isochronous USB 3 transfers. The kernel's default 16 MB usbfs buffer is too
small and shows up as dropped frames and floods of `packets were lost` messages. Check:

```sh
cat /sys/module/usbcore/parameters/usbfs_memory_mb
```

It should print `1000` (at least 256). On NixOS, `hardware.kinectv2.enable = true` from this flake's
`nixosModules.kinectv2` sets `usbcore.usbfs_memory_mb=1000` (option `hardware.kinectv2.usbfsMemoryMB`). `usbcore` is
built into the NixOS kernel, so this goes on the kernel command line and **needs a reboot**; a `modprobe.d` option is
silently ignored. Elsewhere, add `usbcore.usbfs_memory_mb=1000` to your boot loader's kernel command line.

Also:
- Use a **USB 3** port, ideally on its own controller; hubs and some front-panel ports don't keep up.
- A single `-2 packets were lost` line right after changing the depth filter is expected (the stream restarts).

## `LIBUSB_ERROR_ACCESS` / "no device connected" (udev permissions)

`lsusb` shows the sensor, but the viewer finds no device or shows an error, and libfreenect2 logs
`LIBUSB_ERROR_ACCESS`:
your user can't open the USB device. The device nodes need udev rules for vendor `045e`, products `02c4`, `02d8` and
`02d9`.

On NixOS, enable the module (see the [README](../README.md), "NixOS module"):

```nix
hardware.kinectv2.enable = true;
# optional: restrict to a group instead of mode 0666 for everyone
hardware.kinectv2.group = "plugdev";
```

With `group` set, your user must be in that group (log out and in again after adding it). After rebuilding, unplug
and replug the sensor so the new rules apply.

Elsewhere, copy libfreenect2's rules file (also installed by this flake's libfreenect2 package at
`lib/udev/rules.d/90-kinect2.rules`) to `/etc/udev/rules.d/`, then run `sudo udevadm control --reload-rules` and
replug the sensor.

## Depth pipeline

`--pipeline` defaults to `cl` when an OpenCL platform is installed, else `cpu`. If depth stays empty with `cl`, try
`--pipeline cpu`. `--pipeline cuda` only works from the CUDA dev shell (`nix develop .#cuda`). On NixOS the OpenCL
driver comes from `hardware.graphics.extraPackages`.
