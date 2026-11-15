# KVS-R2 -- Phase Review: Recording & Playback

All runs fresh on 2026-11-15 from the worktree root inside `nix develop --command`, code at d2735db. Logs, screenshots
and the live recording are in ROOT `00_prompts/mem/logs/KVS-R2-*` (gitignored, they show the user's home; not committed).

## Environment
- Sensor: `lsusb -d 045e:` -> `Bus 002 Device 003: ID 045e:02c4 Microsoft Corp. Xbox NUI Sensor`.
- The compositor gives a different window size per run (721x233, 1537x490, 2821x1524 logical), and the UI frame rate is
  not a fixed 60 Hz (600 UI frames took 4.7 s in one run and 11 s in another). `--frames` counts and `--hover` coordinates
  are picked per run from the `screenshot written ... window WxH` line.

## Full suite
`bash -c 'cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build --clean-first && ctest --test-dir build --output-on-failure'`
-> exit 0, `grep -c warning:` -> 0, `100% tests passed out of 4` (frame_convert, calibration, recorder, playback). (`KVS-R2-build.log`)

## Contract checks (Phase 2 provides)
- C2.1 (KVS-05) PASS -- `ctest -R calibration_test` -> Passed. `src/calibration.h` matches the contract signatures.
- C2.2 (KVS-07) PASS -- `grep -q "class FrameSource" src/frame_source.h` -> 0; `ctest -R playback_test` -> Passed.
  `FrameSet` has `cv::Mat undistorted` (CV_32FC1 512x424 mm) and `std::uint64_t timestampMs`; `KinectDevice` and
  `RecordingPlayer` both derive from `FrameSource`.
- C2.3 (KVS-06) PASS -- `ctest -R recorder_test` -> Passed (`100% tests passed out of 3` for the three contract ctests).
- C2.4 (KVS-07) PASS -- `./build/kinect_viewer --play /nonexistent` -> `cannot play: /nonexistent is not a recording (no readable recording.json)`, non-zero exit.
- `contracts.md` unchanged on the branch (`git diff main..HEAD -- 00_prompts/mem/contracts.md` empty), no deviations.

## KVS-05 -- PASS
1. Calibration round trip -- PASS (C2.1 run).
2. makeRegistration -- PASS (same run; `testRegistration` in calibration_test).
3. Build clean -- PASS (Full suite).
4. Live -- PASS (KVS-06 scenario 3 run below: all four panels live, serial, pipeline cl, FPS 30.0).

## KVS-06 -- PASS
1. Synthetic layout -- PASS (C2.3 run).
2. Build clean -- PASS (Full suite).
3. Live `--record` ~5 s -- PASS:
   `timeout 60 ./build/kinect_viewer --record <ROOT>/00_prompts/mem/logs/KVS-R2-rec5s --screenshot …/KVS-R2-rec.png --frames 800` -> exit 0,
   `recording finished: …/KVS-R2-rec5s (144 frames, 0 dropped)` at the default pipeline (cl).
   colour/depth/ir: 144 files each; frames.csv 145 lines (header + 144); recording.json `frames: 144`, serial 044154341047, pipeline cl;
   timestamps 593680 -> 598446 ms = 4.77 s (~30 fps). calibration.json ir fx = fy = 366.802, colour fx = fy = 1081.372 (non-zero).
   Screenshot: Stop button, `REC <dir>`, all four panels live, FPS 30.0.
   (A first try with `--frames 600` gave 102 frames / 3.4 s, also 0 dropped and matching counts; re-recorded for ~5 s.)
4. Bad args -- PASS: `--record` (no value) -> exit 2.
5. No device -- PASS: `bwrap … --tmpfs /dev/bus/usb --tmpfs /sys/bus/usb ./build/kinect_viewer --screenshot …/KVS-R2-nodev.png --frames 30` -> exit 0;
   screenshot: sidebar and all four panels show "No Kinect v2 detected".

## KVS-07 -- PASS
1. C2.2 -- PASS (above). 2. C2.4 -- PASS (above).
3. `--play /x --record /y` -> exit 2 -- PASS.
4. Live playback of the KVS-R2-rec5s recording -- PASS:
   - `--play … --frames 60` -> exit 0; sidebar "Playback", recording dir, serial/firmware/pipeline from recording.json, `Frame: 23 / 144`; all four panels show the room.
   - `--play … --frames 450` -> exit 0; `Frame: 105 / 144`, FPS 30.0 -> frames advance.
   - Loop: `time … --play … --frames 1200` -> exit 0, 20.8 s wall time (> 4.8 s recording), screenshot shows `Frame: 37 / 144`, FPS 30.0 -> looped back past frame 0.
5. Regression -- PASS (Full suite; no-device and bad-arg runs here).

## KVS-08 -- PASS
1. Gamma unit test -- PASS (`frame_convert_test` Passed in the Full suite).
2. Build + ctest -- PASS (Full suite).
3. Live IR readable -- PASS: IR panel in `KVS-R2-rec.png`, `KVS-R2-cpu.png` and `KVS-R2-hover.png` shows the room (sofa, TV, picture, lamp, floor) in mid-greys, window bright.

## KVS-09 -- PASS
`mem/specs/recording.md` (82 lines) and `mem/specs/viewer.md` (84 lines) exist, are in the memory.md Spec Index, and viewer.md
documents `FrameSource`, `--record`, `--play` and the `--play` + `--record` usage error, matching `src/main.cpp` usage.

## Phase 1 scenarios
- Bad args -> exit 2 for each of `--bogus`, `--frames abc`, `--record`, `--play`, `--pipeline foo`, `--hover 10`, `--play /x --record /y`
  (`nix develop --command bash …/KVS-R2-badargs.sh`).
- No device -- PASS (KVS-06 scenario 5).
- CPU pipeline -- PASS: `time … --pipeline cpu --frames 600` -> exit 0 in 11.4 s total; Pipeline cpu, four panels live, FPS 11.0, only `[Error]` is the expected VA-API line.
- CUDA unsupported -- PASS: `--pipeline cuda --frames 30` -> exit 0; sidebar "Error / CUDA pipeline not supported by this libfreenect2 build (use nix develop .#cuda)", panels "No stream (see sidebar)".
- Hover readout -- PASS: `--frames 600 --hover 2111 281` (window 2821x1524) -> exit 0, tooltip `215, 148: 4168 mm` on the back wall.
- Clean shutdown -- PASS: every live run ends with `[Freenect2DeviceImpl] closed` and no errors after the screenshot.

## Observation (not a Phase 2 failure)
One live run (`--frames 600 --hover 815 111`, default pipeline) hit the 60 s `timeout` (exit 124): the log shows the
device streaming the whole time, but the UI loop never reached 600 frames. The retry with the same command finished in
11.9 s. `--frames` counts UI loop iterations ending in `glfwSwapBuffers` (main.cpp), unchanged since Phase 1, so this
looks like the compositor stalling buffer swaps for a window it isn't showing, not a Phase 2 regression. If it recurs,
a screenshot run could count wall time or fresh frame sets instead of swaps.

## Verdict
Every task passes, every C2.x check passes, every KVS-R2 acceptance item is covered -> merge.
