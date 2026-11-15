# KVS-17 -- Flake package + app: `packages.kinect-viewer` and `apps.default`

## Assumptions (checked)
- The repo's CMake has no `install()` rules yet -> must add `install(TARGETS kinect_viewer kvs_export)` (checked CMakeLists.txt).
- The only network fetch in the CMake build is Dear ImGui (`FetchContent_Declare(imgui ... GIT_TAG v1.93.0)`); `FETCHCONTENT_SOURCE_DIR_IMGUI` makes FetchContent use a local dir instead (checked CMakeLists.txt).
- The binaries load no runtime data files (no fonts/shaders/source-dir paths): `grep -rn '\.ttf\|\.glsl\|CMAKE_SOURCE_DIR\|getenv' src tools` finds nothing relevant.
- `kinect_viewer --help` prints usage and exits 2 (unknown-flag path); `kvs_export --help` prints usage and exits 0. The task only needs usage printed, so no change to `--help` handling.
- Existing flake outputs to keep working: `packages.{default,libfreenect2,libfreenect2-cuda}`, `devShells.{default,cuda}`, `overlays.default`, `lib.libfreenect2`, `nixosModules.kinectv2`. `packages.default` stays libfreenect2 (task asks only for `apps.default`).

## Proof Scenarios
1. C5.1 package builds with both binaries -- Given: clean checkout of the branch / When: `nix build .#kinect-viewer && test -x result/bin/kinect_viewer && test -x result/bin/kvs_export` / Then: exit 0 / Result:
2. `nix run .` starts the viewer -- When: `nix run . -- --help` / Then: prints `usage: kinect_viewer ...` / Result:
3. Packaged viewer actually runs -- When: `timeout 60 nix run . -- --play <synthetic recording> --screenshot /tmp/x.png --frames 30` / Then: exit 0, `screenshot written` / Result:
4. Packaged `kvs_export` runs -- When: `result/bin/kvs_export --help` / Then: usage, exit 0 / Result:
5. Existing outputs still evaluate/build -- When: `nix flake check --no-build` and `nix build .#libfreenect2 .#default --dry-run`, `nix develop --command true` / Then: exit 0 / Result:
6. Dev build unaffected -- When: dev-shell cmake configure+build+ctest / Then: 100% tests pass / Result:

## Report
### Status: BLOCKED (2026-11-15)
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
