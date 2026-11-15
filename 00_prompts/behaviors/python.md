<!-- behavior: python -->
# Python Defaults

## Applies When
Any task that involves Python source code — application logic, scripts, tests, or tooling.

## Rules
- Follow the project's existing code style. If none is established, use ruff's defaults.
- Use type hints on all function signatures (parameters and return types).
- Imports must be organized: stdlib → third-party → local, separated by blank lines.
- No bare `except:` — always catch specific exceptions.
- No mutable default arguments (`def f(items=[])` → `def f(items=None)`).
- Use `pathlib.Path` over `os.path` for file operations in new code.
- Virtual environment must be active when running or testing.

## Testing
- **Use pytest for all testing.** No unittest unless the project already uses it.
- During a task, run the tests that cover what you changed:
  ```
  pytest -v tests/path/to/test_module.py
  pytest -v -k "test_name_pattern"
  ```
- The Phase Review runs the full suite (`pytest -v`). Run it during a task only if your change is cross-cutting.
- Test files mirror source structure: `src/auth/handler.py` → `tests/auth/test_handler.py`
- Use fixtures when several tests genuinely share setup; keep tests independent of each other.
- Aim for behavior-based tests, not implementation-based.

## Tooling
- **pytest** — test runner (mandatory)
- **ruff** — linting and formatting. Run before every commit:
  ```
  ruff check . --fix
  ruff format .
  ```
- **mypy** or **pyright** — type checking (if the project has a config for it):
  ```
  mypy .
  ```
- Use `pip freeze` or check `pyproject.toml` / `requirements.txt` for dependency versions
