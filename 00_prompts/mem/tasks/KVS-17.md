# KVS-17 -- Flake package + app: `packages.kinect-viewer` and `apps.default`

## Assumptions (checked)
- The repo's CMake has no `install()` rules yet -> must add `install(TARGETS kinect_viewer kvs_export)` (checked CMakeLists.txt).
- The only network fetch in the CMake build is Dear ImGui (`FetchContent_Declare(imgui ... GIT_TAG v1.93.0)`); `FETCHCONTENT_SOURCE_DIR_IMGUI` makes FetchContent use a local dir instead (checked CMakeLists.txt).
- The binaries load no runtime data files (no fonts/shaders/source-dir paths): `grep -rn '\.ttf\|\.glsl\|CMAKE_SOURCE_DIR\|getenv' src tools` finds nothing relevant.
- `kinect_viewer --help` prints usage and exits 2 (unknown-flag path); `kvs_export --help` prints usage and exits 0. The task only needs usage printed, so no change to `--help` handling.
- Existing flake outputs to keep working: `packages.{default,libfreenect2,libfreenect2-cuda}`, `devShells.{default,cuda}`, `overlays.default`, `lib.libfreenect2`, `nixosModules.kinectv2`. `packages.default` stays libfreenect2 (task asks only for `apps.default`).

## Proof Scenarios
1. C5.1 package builds with both binaries -- Given: clean committed tree (72f61ff) / When: `nix build .#kinect-viewer && test -x result/bin/kinect_viewer && test -x result/bin/kvs_export` / Then: exit 0 / Result: PASS
   `nix build .#kinect-viewer -L > logs/KVS-17-build.log 2>&1 && test -x ... && echo C5.1_OK` -> `C5.1_OK`
2. `nix run .` starts the viewer -- When: `nix run . -- --help` / Then: prints `usage: kinect_viewer ...` / Result: PASS
   -> `usage: kinect_viewer [--pipeline cpu|gl|cl|cuda] [--screenshot FILE.png] [--ply FILE.ply] [--frames N] [--hover X Y] [--depth-range MIN MAX] [--record DIR | --play DIR]`
3. Packaged viewer actually runs -- Deviation: the tests delete their synthetic recordings, so this ran live on the sensor instead of `--play`. When: `timeout 90 nix run . -- --screenshot <logs>/KVS-17-shot.png --frames 200` / Then: exit 0, panels live / Result: PASS
   -> `RUN_EXIT_0`. The screenshot showed serial 044154341047, firmware 4.0.3917.0, pipeline cl, colour/depth/IR FPS 14.8, and all four panels plus the 3D cloud showing live images. The screenshot was deleted afterwards because it shows the user's home.
   (With `--frames 30`, the panels still said "Waiting for frames": 30 frames is shorter than the sensor's start-up time.)
4. Packaged `kvs_export` runs -- When: `nix develop --command sh tests/export_cli_test.sh result/bin/kvs_export` (covers `--help` exit 0 + usage, exit 2 on bad args, exit 1 on bad input) / Result: PASS
   -> `export_cli_test passed`
5. Existing outputs still evaluate/build -- When: `nix flake check --no-build`; `nix build .#libfreenect2 .#default .#kinect-viewer --dry-run`; `nix develop --command true` / Then: exit 0 / Result: PASS (after fix)
   It first FAILED: `packages.libfreenect2-cuda` would not evaluate ("Refusing to evaluate package 'cuda13.5-libnvvm…' … unfree"). This was already broken on main: `nix eval <root>#packages.x86_64-linux.libfreenect2-cuda.drvPath` failed the same way with an unchanged flake.lock. Fixed in 72f61ff.
   After the fix: `CHECK_OK`. All of packages.{default,libfreenect2,libfreenect2-cuda,kinect-viewer}, apps.default, devShells.{default,cuda} and nixosModules were checked. The dry-run needs only kinect-viewer (libfreenect2 is already in the store, so its derivation is unchanged). Prints `DEVSHELL_OK`.
6. Dev build unaffected -- When: `nix develop --command bash -c "cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build --output-on-failure"` / Result: PASS
   -> `100% tests passed out of 7` (frame_convert, calibration, recorder, playback, point_cloud, export, export_cli)

## Report
### Summary
`nix build .#kinect-viewer` builds both binaries, and `nix run .` starts the viewer, which works live with the sensor. The CUDA unfree allowlist was already broken on main; it now matches by licence instead of package name.
### Files Changed
- `CMakeLists.txt` -- install rule for both binaries
- `flake.nix` -- `packages.kinect-viewer` (ImGui v1.93.0 `sha256-SSrZe05l78C2nea80JmK6Xc8VPYdnRkrOVXG1sYo2VE=`), `apps.default`, and a CUDA-EULA-by-licence `allowUnfreePredicate`
### Challenges & Resolutions
- The first run was blocked because nix commands needed approval -> the manager allowed them, and the hash came from the `got:` line of the build.
- The CUDA name allowlist went stale when nixpkgs renamed packages (cccl, libnvvm, cuda_crt). It now matches `shortName == "CUDA EULA"`, which still allows only CUDA. Comparing against `lib.licenses.nvidiaCuda` by equality failed because cuda_cudart uses its own copy of the licence attrset.

### History: blocked earlier on 2026-11-15
Done and committed:
- `CMakeLists.txt` -- `install(TARGETS kinect_viewer kvs_export RUNTIME DESTINATION bin)`; verified with
  `cmake --install build --prefix build/install-check` in the dev shell (installs exactly those two binaries).
- `flake.nix` -- WIP `packages.<sys>.kinect-viewer` (cmake/ninja/pkg-config; libfreenect2, opencv, glfw, libGL;
  `FETCHCONTENT_SOURCE_DIR_IMGUI` = `fetchFromGitHub ocornut/imgui v1.93.0`) and `apps.<sys>.default` ->
  `lib.getExe kinect-viewer`. The ImGui hash is still `lib.fakeHash`.

Blocker: the worker session is not permitted to run `nix build`, `nix eval` or `nix flake prefetch` (each needs
interactive approval), so it can neither obtain the real ImGui hash nor run proof scenarios 1-5.

To finish (human, or a worker with those commands allowed):
1. `nix build .#kinect-viewer` -> copy the `got: sha256-...` into `hash =` in flake.nix (replace `pkgs.lib.fakeHash`).
2. `nix build .#kinect-viewer` again; fix any build issue; run proof scenarios 1-6 and record the output above.
