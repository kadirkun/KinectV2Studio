---
name: kinect-run
description: Use when running the viewer against the real Kinect v2 sensor or checking that the sensor is connected.
---

# Kinect Run

## When
Any task that runs the app for verification, especially the Phase Review.

## Steps
1. Check the sensor is enumerated (Kinect v2 = vendor 045e, product 02c4 or 02d8):
   ```
   nix develop --command lsusb -d 045e:
   ```
   No 02c4/02d8 line → the sensor is not plugged in. Hardware checks are blocked: `needs-human=plug in the Kinect v2 (USB 3) and its power supply`. Still run every no-device check.
2. Check usbfs memory is raised: `cat /sys/module/usbcore/parameters/usbfs_memory_mb` must print ≥ 256 (1000 expected).
3. Build (see behaviors/cpp.md), then run the screenshot check with a timeout so a hang can't stall the iteration:
   ```
   nix develop --command timeout 60 ./build/kinect_viewer --screenshot 00_prompts/mem/logs/viewer.png --frames 120 > 00_prompts/mem/logs/viewer-run.log 2>&1; echo "exit=$?"
   ```
4. Open `00_prompts/mem/logs/viewer.png` with the Read tool and look at it: are the panels showing images, is the sidebar text readable?
5. Cross-check the sensor independently if the viewer fails: `nix develop --command timeout 20 Protonect cpu -frames 100`.

## Rules
- Always wrap app runs in `timeout`. Never leave the viewer running in the foreground.
- Default depth pipeline here is `cl` (OpenCL works since the nixpkgs update). The app disables VA-API in-process; raw `Protonect` needs `env LIBVA_DRIVER_NAME=bogus`.
- Screenshots and recordings show the user's home: keep them in `00_prompts/mem/logs/` or `recordings/` (both gitignored). Never commit them.

## Failure Modes
- `LIBUSB_ERROR_ACCESS` / "no device connected" while lsusb shows the sensor → udev rules missing (`nixosModules.kinectv2`): `needs-human`.
- Dropped frames / "packet ... lost" floods → usbfs memory too low or a USB 2 port: report it, don't work around it in code.
- `exit=124` → the app hung; that's a bug in the app, not a flaky check.
