<!-- behavior: cpp -->
# C++ Defaults

## Applies When
Any task that touches C++ sources, headers or CMake files.

## Rules
- C++17. Build with `-Wall -Wextra`; new code adds no warnings.
- Everything builds inside the flake's dev shell. Never install packages globally or add system paths to CMake.
- Third-party code not in the flake comes through CMake `FetchContent` pinned to a tag or commit, never a branch.
- RAII for every resource (libfreenect2 device, GL textures, threads). No raw `new`/`delete`.
- Threads share state only through a mutex or atomics; joined on shutdown, never detached.
- Run `clang-format` on changed files if a `.clang-format` exists.

## Testing
- No test framework: each test is a small executable in `tests/` using `assert` (built with asserts on), registered with `add_test`.
- Pure logic (conversions, parsing) gets a test. GL/UI and hardware paths are checked by running the app (`--screenshot`).
- Commands (from the worktree root):
  ```
  nix develop --command bash -c 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build && ctest --test-dir build --output-on-failure'
  ```
  The first configure downloads FetchContent deps; log it to `00_prompts/mem/logs/` as a long-running command.

## Tooling
- cmake, ninja, pkg-config, gdb, clang-tools (clangd, clang-format) — all from `nix develop`.
