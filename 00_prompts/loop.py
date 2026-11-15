#!/usr/bin/env python3
"""
Ralph Loop — drives Claude CLI for planning, execution, and ad-hoc queries.

Usage:
    python3 00_prompts/loop.py plan              # Interactive planning session
    python3 00_prompts/loop.py run [max_iter]    # Sequential execution loop (one phase at a time)
    python3 00_prompts/loop.py parallel          # Parallel execution of independent phases
    python3 00_prompts/loop.py run-phase N [max_iter]  # Worker iterations for phase N only (manager slots)
    python3 00_prompts/loop.py adhoc "question"  # One-off question about the project
    python3 00_prompts/loop.py status            # Show phase status and branch info
    python3 00_prompts/loop.py create-skill "name" "description"  # Create a skill file via adhoc agent

Worker helpers (called by agents; safe to run concurrently, they take a repo lock):
    python3 00_prompts/loop.py worktree N                      # Ensure phase N's worktree exists, print its path
    python3 00_prompts/loop.py todo ID STATE [--set k=v] [--drop k]  # Update a task line on main and commit
    python3 00_prompts/loop.py todo-commit "message"           # Commit hand edits to todo.md on main
    python3 00_prompts/loop.py merge N                         # Merge phase N into main, remove its worktree

Layout: the project root stays on `main`. Phase work happens in .worktrees/{branch}.
todo.md lives on main only; branch edits to it are discarded at merge.

Global flags:
    --raw                             # Raw output mode (no spinner/formatting)

Legacy (backward-compatible):
    python3 00_prompts/loop.py [max_iter]        # Same as 'run'
"""

import contextlib
import fcntl
import json
import os
import pty
import re
import signal
import subprocess
import sys
import threading
import itertools
from concurrent.futures import ProcessPoolExecutor, as_completed
from datetime import datetime, timezone

# loop.py lives in 00_prompts/; claude and git run from the project root above it.
PROMPTS_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.dirname(PROMPTS_DIR)

PROMPT_FILE = os.path.join(PROMPTS_DIR, "prompt.md")
PLANNING_PROMPT_FILE = os.path.join(PROMPTS_DIR, "planning_prompt.md")
ADHOC_PROMPT_FILE = os.path.join(PROMPTS_DIR, "adhoc_prompt.md")
STOP_FILE = os.path.join(PROMPTS_DIR, "STOP.md")
TODO_FILE = os.path.join(PROMPTS_DIR, "mem", "todo.md")
SKILLS_DIR = os.path.join(PROMPTS_DIR, "skills")
LOG_FILE = os.path.join(PROMPTS_DIR, "loop.log")

MAIN_BRANCH = os.environ.get("RALPH_MAIN_BRANCH", "main")
TODO_REL = "00_prompts/mem/todo.md"
LOCK_FILE = os.path.join(PROMPTS_DIR, ".loop.lock")
WORKTREES_DIR = os.path.join(PROJECT_ROOT, ".worktrees")
# Not committed: per-machine state that would conflict across branches.
LOCAL_ONLY_PATHS = [".worktrees/", "00_prompts/.loop.lock", "00_prompts/mem/progress/",
                    "00_prompts/mem/logs/", "00_prompts/*.log", "00_prompts/STOP.md"]

_active_pid: int | None = None
_raw_mode: bool = False

# ── ANSI helpers ─────────────────────────────────────────────────────────────

_NO_COLOR = os.environ.get("NO_COLOR") is not None

def _ansi(code: str, text: str) -> str:
    if _NO_COLOR or not sys.stdout.isatty():
        return text
    return f"\033[{code}m{text}\033[0m"

def _dim(text: str) -> str: return _ansi("2", text)
def _bold(text: str) -> str: return _ansi("1", text)
def _cyan(text: str) -> str: return _ansi("36", text)
def _green(text: str) -> str: return _ansi("32", text)
def _yellow(text: str) -> str: return _ansi("33", text)
def _red(text: str) -> str: return _ansi("31", text)
def _magenta(text: str) -> str: return _ansi("35", text)


# ── Spinner ──────────────────────────────────────────────────────────────────

class Spinner:
    """Animated spinner that runs in a background thread."""

    _FRAMES = ["⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"]

    def __init__(self, label: str = "Thinking"):
        self._label = label
        self._stop_event = threading.Event()
        self._thread: threading.Thread | None = None

    def _run(self) -> None:
        frames = itertools.cycle(self._FRAMES)
        while not self._stop_event.is_set():
            frame = next(frames)
            if sys.stdout.isatty() and not _NO_COLOR:
                sys.stdout.write(f"\r  {_cyan(frame)} {_dim(self._label)}  ")
                sys.stdout.flush()
            self._stop_event.wait(0.08)
        # Clear spinner line
        if sys.stdout.isatty():
            sys.stdout.write("\r" + " " * 40 + "\r")
            sys.stdout.flush()

    def start(self) -> "Spinner":
        self._stop_event.clear()
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()
        return self

    def stop(self) -> None:
        self._stop_event.set()
        if self._thread:
            self._thread.join()

    def update(self, label: str) -> None:
        self._label = label


def log(message: str) -> None:
    """Print to stdout and append to log file."""
    print(message, flush=True)
    # Strip ANSI codes for the log file
    clean = re.sub(r"\033\[[0-9;]*m", "", message)
    with open(LOG_FILE, "a") as f:
        f.write(clean + "\n")


def _handle_sigint(_sig, _frame):
    """Kill the active claude process, then exit."""
    if _active_pid:
        try:
            os.kill(_active_pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
    log("\nInterrupted.")
    sys.exit(130)


def read_file(path: str) -> str:
    with open(path) as f:
        return f.read()


def _format_stream_event(line: str, spinner: Spinner | None = None) -> str | None:
    """Parse a stream-json line and return a human-readable summary, or None to skip.

    Also updates the spinner label for long-running operations.
    """
    try:
        event = json.loads(line)
    except (json.JSONDecodeError, ValueError):
        return None

    etype = event.get("type", "")

    if etype == "assistant":
        msg_obj = event.get("message", {})
        if not isinstance(msg_obj, dict):
            return None
        content = msg_obj.get("content", [])
        lines: list[str] = []
        for block in content:
            if not isinstance(block, dict):
                continue
            btype = block.get("type")
            if btype == "text":
                text = block.get("text", "").strip()
                if text:
                    if spinner:
                        spinner.update("Responding")
                    preview = text[:300].replace("\n", " ")
                    lines.append(f"  {_dim('>')} {preview}")
            elif btype == "tool_use":
                tool = block.get("name", "unknown")
                tool_input = block.get("input", {}) or {}
                desc = tool_input.get("description") or tool_input.get("command") \
                    or tool_input.get("file_path") or tool_input.get("pattern") or ""
                if spinner:
                    spinner.update(f"Running {tool}")
                icon = _tool_icon(tool)
                label = f"{icon} {_cyan(tool)}"
                if desc:
                    label += f" {_dim(str(desc)[:120])}"
                lines.append(f"  {label}")
        return "\n".join(lines) if lines else None

    elif etype == "user":
        # Tool results arrive as user messages with content blocks of type tool_result
        msg_obj = event.get("message", {})
        if not isinstance(msg_obj, dict):
            return None
        content = msg_obj.get("content", [])
        lines: list[str] = []
        for block in content:
            if not isinstance(block, dict) or block.get("type") != "tool_result":
                continue
            is_err = block.get("is_error", False)
            if spinner:
                spinner.update("Thinking")
            marker = _red("-> ERROR") if is_err else _green("-> ok")
            lines.append(f"  {_dim('result')} {marker}")
        return "\n".join(lines) if lines else None

    elif etype == "result":
        if spinner:
            spinner.stop()
        cost = event.get("total_cost_usd") or event.get("cost_usd")
        duration = event.get("duration_ms")
        parts = []
        if duration is not None:
            parts.append(f"{duration / 1000:.1f}s")
        if cost is not None:
            parts.append(f"${cost:.4f}")
        summary = " | ".join(parts)
        return f"\n  {_green('Done')} {_dim(summary)}"

    return None


def _tool_icon(tool: str) -> str:
    """Return a unicode icon for known tool types."""
    icons = {
        "Read": "📖", "Edit": "✏️ ", "Write": "📝",
        "Bash": "⚡", "Grep": "🔍", "Glob": "📂",
        "Agent": "🤖", "WebFetch": "🌐", "WebSearch": "🌐",
        "TaskCreate": "📋", "TaskUpdate": "📋",
    }
    return icons.get(tool, "🔧")


def run_claude(prompt: str, *, continue_session: bool = False) -> int:
    """Run claude CLI. Uses stream-json with rich display by default, or raw pty if --raw."""
    global _active_pid

    if _raw_mode:
        return _run_claude_raw(prompt, continue_session=continue_session)
    return _run_claude_stream_json(prompt, continue_session=continue_session)


def _run_claude_raw(prompt: str, *, continue_session: bool = False) -> int:
    """Run claude CLI via pty.fork() for raw real-time streaming, tee output to log."""
    global _active_pid

    pid, master_fd = pty.fork()

    if pid == 0:
        env = os.environ.copy()
        env.pop("CLAUDECODE", None)
        args = ["claude"]
        if continue_session:
            args.append("--continue")
        args.extend(["-p", prompt, "--output-format", "text"])
        os.execvpe("claude", args, env)

    _active_pid = pid

    with open(LOG_FILE, "ab") as log_f:
        while True:
            try:
                chunk = os.read(master_fd, 1024)
            except OSError:
                break
            if not chunk:
                break
            sys.stdout.buffer.write(chunk)
            sys.stdout.buffer.flush()
            log_f.write(chunk)
            log_f.flush()

    os.close(master_fd)
    _, status = os.waitpid(pid, 0)
    _active_pid = None

    if os.WIFEXITED(status):
        return os.WEXITSTATUS(status)
    return 1


def _run_claude_stream_json(prompt: str, *, continue_session: bool = False) -> int:
    """Run claude CLI with --output-format stream-json, with spinner and rich display."""
    global _active_pid

    env = os.environ.copy()
    env.pop("CLAUDECODE", None)
    args = ["claude"]
    if continue_session:
        args.append("--continue")
    args.extend(["-p", prompt, "--output-format", "stream-json", "--verbose"])

    proc = subprocess.Popen(
        args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        env=env, cwd=PROJECT_ROOT
    )
    _active_pid = proc.pid

    spinner = Spinner("Thinking").start()
    step_count = 0

    with open(LOG_FILE, "ab") as log_f:
        for raw_line in proc.stdout:
            log_f.write(raw_line)
            log_f.flush()

            line = raw_line.decode("utf-8", errors="replace").strip()
            if not line:
                continue

            formatted = _format_stream_event(line, spinner=spinner)
            if formatted:
                spinner.stop()
                step_count += 1
                step_num = _dim(f"[{step_count}]")
                print(f"{step_num}{formatted}", flush=True)
                # Restart spinner unless this was the final result
                try:
                    event = json.loads(line)
                    if event.get("type") != "result":
                        spinner.start()
                except (json.JSONDecodeError, ValueError):
                    spinner.start()

    spinner.stop()
    proc.wait()
    _active_pid = None
    return proc.returncode


# ── Phase parsing ────────────────────────────────────────────────────────────


class Phase:
    """Parsed phase from todo.md."""

    def __init__(self, number: int, name: str, branch: str,
                 depends_phases: list[int], skills: list[str],
                 tasks: list[str]):
        self.number = number
        self.name = name
        self.branch = branch
        self.depends_phases = depends_phases
        self.skills = skills
        self.tasks = tasks  # raw task lines

    @property
    def is_complete(self) -> bool:
        """Nothing left to run: all tasks are [x] or [!]."""
        for task in self.tasks:
            if re.match(r"\s*-\s*\[ \]", task) or re.match(r"\s*-\s*\[~\]", task):
                return False
        return len(self.tasks) > 0

    @property
    def is_done(self) -> bool:
        """All tasks [x]. The Phase Review is marked [x] only after the merge, so done = merged."""
        return len(self.tasks) > 0 and all(re.match(r"\s*-\s*\[x\]", t) for t in self.tasks)

    @property
    def has_pending_tasks(self) -> bool:
        """Has at least one [ ] or [~] task."""
        for task in self.tasks:
            if re.match(r"\s*-\s*\[ \]", task) or re.match(r"\s*-\s*\[~\]", task):
                return True
        return False

    def __repr__(self) -> str:
        status = "done" if self.is_complete else "pending"
        deps = f" depends:{self.depends_phases}" if self.depends_phases else ""
        return f"Phase {self.number} -- {self.name} [{status}]{deps} ({self.branch})"


def parse_phases(todo_path: str) -> list[Phase]:
    """Parse todo.md into Phase objects."""
    if not os.path.isfile(todo_path):
        return []

    content = read_file(todo_path)
    phases: list[Phase] = []
    current_phase: Phase | None = None

    # Pattern: ## Phase {N} -- {Name} {branch: ...} {depends-phase: ...} {skills: ...}
    phase_re = re.compile(
        r"^##\s+Phase\s+(\d+)\s+--\s+(.+?)(?:\s+\{|$)"
    )
    branch_re = re.compile(r"\{branch:\s*([^}]+)\}")
    depends_re = re.compile(r"\{depends-phase:\s*([^}]+)\}")
    skills_re = re.compile(r"\{skills:\s*([^}]+)\}")
    task_re = re.compile(r"^\s*-\s*\[[ x~!]\]")

    for line in content.splitlines():
        phase_match = phase_re.match(line)
        if phase_match:
            # Save previous phase
            if current_phase:
                phases.append(current_phase)

            number = int(phase_match.group(1))
            name = phase_match.group(2).strip()

            branch_match = branch_re.search(line)
            branch = branch_match.group(1).strip() if branch_match else ""

            depends_match = depends_re.search(line)
            depends_phases = []
            if depends_match:
                depends_phases = [
                    int(d.strip()) for d in depends_match.group(1).split(",")
                ]

            skills_match = skills_re.search(line)
            skills = []
            if skills_match:
                skills = [s.strip() for s in skills_match.group(1).split(",")]

            current_phase = Phase(number, name, branch, depends_phases, skills, [])
        elif task_re.match(line) and current_phase:
            current_phase.tasks.append(line)

    if current_phase:
        phases.append(current_phase)

    return phases


def get_runnable_phases(phases: list[Phase]) -> list[Phase]:
    """Return phases that have pending tasks and whose dependencies are done (merged)."""
    completed_numbers = {p.number for p in phases if p.is_done}
    runnable = []
    for phase in phases:
        if not phase.has_pending_tasks:
            continue
        if all(dep in completed_numbers for dep in phase.depends_phases):
            runnable.append(phase)
    return runnable


def branch_exists(branch: str) -> bool:
    """Check if a git branch exists locally."""
    return git("show-ref", "--verify", "--quiet", f"refs/heads/{branch}", check=False).returncode == 0


# ── Worker helpers: worktrees, todo on main, merge ───────────────────────────
#
# The project root stays on MAIN_BRANCH. Each phase gets a worktree in
# .worktrees/{branch}. todo.md is shared state and lives on main only; workers
# change it through `todo` / `todo-commit`, which serialize on a file lock so
# parallel phases don't race on the main checkout.


class HelperError(Exception):
    def __init__(self, message: str, code: int = 1):
        super().__init__(message)
        self.code = code


def git(*args: str, cwd: str = PROJECT_ROOT, check: bool = True) -> subprocess.CompletedProcess:
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        raise HelperError(f"git {' '.join(args)} failed:\n{detail}")
    return result


@contextlib.contextmanager
def repo_lock():
    with open(LOCK_FILE, "w") as fh:
        fcntl.flock(fh, fcntl.LOCK_EX)
        try:
            yield
        finally:
            fcntl.flock(fh, fcntl.LOCK_UN)


def has_remote() -> bool:
    return bool(git("remote", check=False).stdout.strip())


def push(branch: str, cwd: str = PROJECT_ROOT) -> None:
    if not has_remote():
        return
    result = git("push", "-u", "origin", branch, cwd=cwd, check=False)
    if result.returncode != 0:
        print(f"warning: push of {branch} failed:\n{result.stderr.strip()}", file=sys.stderr)


def ensure_local_excludes() -> None:
    """Keep worktrees, locks and progress files out of git without touching .gitignore."""
    common = git("rev-parse", "--git-common-dir").stdout.strip()
    exclude = os.path.join(PROJECT_ROOT, common, "info", "exclude")
    os.makedirs(os.path.dirname(exclude), exist_ok=True)
    existing = read_file(exclude).splitlines() if os.path.isfile(exclude) else []
    missing = [p for p in LOCAL_ONLY_PATHS if p not in existing]
    if missing:
        with open(exclude, "a") as fh:
            fh.write("\n# ralph-loop local state\n" + "\n".join(missing) + "\n")


def ensure_root_on_main() -> None:
    toplevel = git("rev-parse", "--show-toplevel").stdout.strip()
    if os.path.realpath(toplevel) != os.path.realpath(PROJECT_ROOT):
        raise HelperError(f"{PROJECT_ROOT} is not the top of a git repository (that is {toplevel})", 2)
    git_dir = os.path.realpath(git("rev-parse", "--absolute-git-dir").stdout.strip())
    common_dir = os.path.realpath(os.path.join(PROJECT_ROOT, git("rev-parse", "--git-common-dir").stdout.strip()))
    if git_dir != common_dir:
        raise HelperError(
            f"this loop.py is the copy inside a worktree ({PROJECT_ROOT}). Run the project root's "
            f"copy by absolute path: python3 <project-root>/00_prompts/loop.py ...", 2)
    current = git("rev-parse", "--abbrev-ref", "HEAD").stdout.strip()
    if current != MAIN_BRANCH:
        raise HelperError(
            f"the project root is on '{current}', expected '{MAIN_BRANCH}'. The root must stay on "
            f"{MAIN_BRANCH}; phase work happens in .worktrees/. Commit or stash, then: "
            f"git -C {PROJECT_ROOT} checkout {MAIN_BRANCH}", 2)


def find_phase(number: int) -> tuple[Phase, list[Phase]]:
    phases = parse_phases(TODO_FILE)
    for phase in phases:
        if phase.number == number:
            if not phase.branch:
                raise HelperError(f"phase {number} has no {{branch:}} in todo.md", 2)
            return phase, phases
    raise HelperError(f"phase {number} not found in todo.md", 2)


def worktree_path(phase: Phase) -> str:
    return os.path.join(WORKTREES_DIR, phase.branch.replace("/", "-"))


def commit_todo(message: str) -> bool:
    git("add", "--", TODO_REL)
    if git("diff", "--cached", "--quiet", "--", TODO_REL, check=False).returncode == 0:
        return False
    git("commit", "-m", message, "--", TODO_REL)
    push(MAIN_BRANCH)
    return True


def cmd_worktree(number: int) -> None:
    with repo_lock():
        ensure_root_on_main()
        ensure_local_excludes()
        phase, phases = find_phase(number)
        path = worktree_path(phase)
        if os.path.isdir(path):
            print(path)
            return
        os.makedirs(WORKTREES_DIR, exist_ok=True)
        remote_ref = f"refs/remotes/origin/{phase.branch}"
        if branch_exists(phase.branch):
            git("worktree", "add", path, phase.branch)
        elif git("show-ref", "--verify", "--quiet", remote_ref, check=False).returncode == 0:
            git("worktree", "add", "--track", "-b", phase.branch, path, f"origin/{phase.branch}")
        else:
            done = {p.number for p in phases if p.is_done}
            waiting = [d for d in phase.depends_phases if d not in done]
            if waiting:
                raise HelperError(f"phase {number} depends on phase(s) {waiting}, not merged yet", 3)
            git("worktree", "add", "-b", phase.branch, path, MAIN_BRANCH)
        print(path)


STATES = {"pending": " ", "active": "~", "done": "x", "blocked": "!", "keep": None}


def cmd_todo(argv: list[str]) -> None:
    if len(argv) < 2 or argv[1] not in STATES:
        raise HelperError("usage: todo TASK-ID {pending|active|done|blocked|keep} "
                          "[--set key=value]... [--drop key]...", 2)
    task_id, state = argv[0], argv[1]
    sets: list[tuple[str, str]] = []
    drops: list[str] = []
    rest = argv[2:]
    while rest:
        flag = rest.pop(0)
        if not rest or flag not in ("--set", "--drop"):
            raise HelperError(f"bad argument: {flag}", 2)
        value = rest.pop(0)
        if flag == "--drop":
            drops.append(value)
        else:
            key, sep, val = value.partition("=")
            if not sep or not key or "}" in val or "{" in val:
                raise HelperError(f"--set needs key=value without braces: {value}", 2)
            sets.append((key.strip(), val.strip()))

    with repo_lock():
        ensure_root_on_main()
        lines = read_file(TODO_FILE).split("\n")
        task_re = re.compile(rf"^\s*-\s*\[[ x~!]\]\s*\[{re.escape(task_id)}\]")
        matches = [i for i, line in enumerate(lines) if task_re.match(line)]
        if len(matches) != 1:
            raise HelperError(f"expected one task line for [{task_id}], found {len(matches)}", 2)
        i = matches[0]
        line = lines[i]
        if STATES[state] is not None:
            line = re.sub(r"\[[ x~!]\]", f"[{STATES[state]}]", line, count=1)
        for key in drops + [k for k, _ in sets]:
            line = re.sub(rf"\s*\{{{re.escape(key)}:[^}}]*\}}", "", line)
        for key, val in sets:
            line = f"{line.rstrip()} {{{key}: {val}}}"
        lines[i] = line
        with open(TODO_FILE, "w") as fh:
            fh.write("\n".join(lines))
        commit_todo(f"chore: todo {task_id} -> {state}")
        print(line.strip())


def cmd_todo_commit(message: str) -> None:
    with repo_lock():
        ensure_root_on_main()
        print("committed" if commit_todo(message) else "nothing to commit")


def cmd_merge(number: int) -> None:
    with repo_lock():
        ensure_root_on_main()
        phase, _ = find_phase(number)
        branch, path = phase.branch, worktree_path(phase)
        if not branch_exists(branch):
            raise HelperError(f"branch {branch} does not exist", 2)
        if os.path.isdir(path) and git("status", "--porcelain", cwd=path).stdout.strip():
            raise HelperError(f"{path} has uncommitted changes; commit them first", 2)

        # todo.md lives on main. Drop any edits a worker made to its stale branch copy,
        # so the merge keeps main's version instead of conflicting with it.
        base = git("merge-base", MAIN_BRANCH, branch).stdout.strip()
        if git("diff", "--quiet", base, branch, "--", TODO_REL, check=False).returncode != 0:
            if not os.path.isdir(path):
                raise HelperError(f"{branch} edits todo.md; create its worktree and retry", 2)
            git("checkout", base, "--", TODO_REL, cwd=path)
            git("commit", "-m", f"chore: drop branch edits to todo.md (it lives on {MAIN_BRANCH})",
                "--", TODO_REL, cwd=path)
            print(f"warning: discarded edits to todo.md on {branch}", file=sys.stderr)

        if has_remote():
            git("pull", "--ff-only", "origin", MAIN_BRANCH, check=False)
        result = git("merge", "--no-ff", branch, "-m",
                     f"merge: {branch} -- Phase {number} {phase.name} complete", check=False)
        if result.returncode != 0:
            git("merge", "--abort", check=False)
            raise HelperError(
                f"merge conflict between {branch} and {MAIN_BRANCH}:\n{result.stdout.strip()}\n"
                f"Resolve it in the worktree: cd {path} && git merge {MAIN_BRANCH}, fix the "
                f"conflicts, re-run the checks, commit, then run merge again.", 3)
        push(MAIN_BRANCH)

        if os.path.isdir(path):
            git("worktree", "remove", path)
        git("branch", "-d", branch, check=False)
        if has_remote():
            git("push", "origin", "--delete", branch, check=False)
        print(f"merged {branch} into {MAIN_BRANCH}")


def preflight() -> None:
    """Runners: the root must be on main before any worker starts."""
    try:
        ensure_root_on_main()
        ensure_local_excludes()
    except HelperError as exc:
        log(_red(f"Error: {exc}"))
        sys.exit(exc.code)


# ── Commands ──────────────────────────────────────────────────────────────────


def cmd_plan() -> None:
    """Interactive planning session with clarification rounds.

    Sends the planning prompt, then loops: show Claude's output -> get user
    response -> continue the conversation.  Type 'done' to end.
    """
    if not os.path.isfile(PLANNING_PROMPT_FILE):
        log(f"Error: planning prompt not found at {PLANNING_PROMPT_FILE}")
        sys.exit(1)

    prompt = read_file(PLANNING_PROMPT_FILE)
    log("=== Planning session started ===")
    log("Sending planning prompt to Claude...\n")

    exit_code = run_claude(prompt)
    if exit_code != 0:
        log(f"Claude exited with code {exit_code}")
        sys.exit(1)

    # Interactive rounds — user answers Claude's questions
    while True:
        print("\n" + "─" * 60)
        print("Your response ('done' to end, empty line to send):")
        print("─" * 60)

        try:
            lines: list[str] = []
            while True:
                line = input()
                if line == "" and lines:
                    break  # empty line after content → send
                if line != "":
                    lines.append(line)
            user_input = "\n".join(lines)
        except (EOFError, KeyboardInterrupt):
            log("\nPlanning session ended.")
            break

        if user_input.strip().lower() == "done":
            log("Planning session ended by user.")
            break

        exit_code = run_claude(user_input, continue_session=True)
        if exit_code != 0:
            log(f"Claude exited with code {exit_code}")
            break

    log("=== Planning session complete ===")


def cmd_run(max_iterations: int = 50) -> None:
    """Sequential execution loop — one task per iteration until STOP.md."""
    now = datetime.now(timezone.utc).astimezone()
    log(_bold(_cyan(f"=== Loop started at {now.strftime('%a %b %d %I:%M:%S %p %Z %Y')} ===")))

    if not os.path.isfile(PROMPT_FILE):
        log(_red(f"Error: prompt file not found at {PROMPT_FILE}"))
        sys.exit(1)

    if os.path.isfile(STOP_FILE):
        log(_yellow("STOP.md already exists. Remove it to re-run the loop."))
        sys.exit(0)

    preflight()
    prompt = read_file(PROMPT_FILE)

    consecutive_failures = 0
    max_consecutive_failures = 3

    for iteration in range(1, max_iterations + 1):
        log(f"\n{_bold(_magenta(f'=== Iteration {iteration} ==='))}")

        exit_code = run_claude(prompt)

        if exit_code != 0:
            consecutive_failures += 1
            log(_yellow(f"claude exited with code {exit_code} "
                f"(failure {consecutive_failures}/{max_consecutive_failures})"))
            if consecutive_failures >= max_consecutive_failures:
                log(_red("Too many consecutive failures. Stopping."))
                sys.exit(1)
            continue

        consecutive_failures = 0
        preflight()  # a worker that switched the root's branch would corrupt the next iteration

        if os.path.isfile(STOP_FILE):
            log(_green(f"STOP.md detected. Loop complete after {iteration} iteration(s)."))
            sys.exit(0)

    log(_yellow(f"Reached max iterations ({max_iterations}). Stopping."))
    sys.exit(1)


def assignment_prompt(phase: Phase) -> str:
    """Worker prompt restricted to one phase, for parallel runs."""
    return read_file(PROMPT_FILE) + (
        f"\n\n---\n\n## Assignment\n\n"
        f"Phase {phase.number} -- {phase.name} (branch `{phase.branch}`, worktree "
        f"`{os.path.relpath(worktree_path(phase), PROJECT_ROOT)}`). Other phases are running "
        f"in parallel: only select tasks from this phase, and don't create STOP.md.\n"
    )


def _run_phase_loop(phase: Phase, max_iterations: int = 20) -> tuple[int, str]:
    """Run the execution loop for a single phase. Returns (exit_code, phase_name).

    Called in a subprocess by cmd_parallel and by cmd_run_phase.
    """
    prompt = assignment_prompt(phase)
    phase_log = os.path.join(PROMPTS_DIR, f"loop-phase-{phase.number}.log")

    consecutive_failures = 0
    max_consecutive_failures = 3

    with open(phase_log, "a") as plog:
        plog.write(f"=== Phase {phase.number} -- {phase.name} started ===\n")
        plog.write(f"Branch: {phase.branch}\n\n")

    for iteration in range(1, max_iterations + 1):
        with open(phase_log, "a") as plog:
            plog.write(f"--- Phase {phase.number} iteration {iteration} ---\n")

        exit_code = run_claude(prompt)

        if exit_code != 0:
            consecutive_failures += 1
            if consecutive_failures >= max_consecutive_failures:
                return (1, f"Phase {phase.number} -- {phase.name}: too many failures")
            continue

        consecutive_failures = 0

        # Re-parse to check if phase is now complete
        phases = parse_phases(TODO_FILE)
        for p in phases:
            if p.number == phase.number and p.is_done:
                return (0, f"Phase {phase.number} -- {phase.name}: complete")
            if p.number == phase.number and p.is_complete:
                return (1, f"Phase {phase.number} -- {phase.name}: stuck, only blocked tasks left")

        if os.path.isfile(STOP_FILE):
            return (0, f"Phase {phase.number} -- {phase.name}: STOP.md detected")

    return (1, f"Phase {phase.number} -- {phase.name}: max iterations reached")


def cmd_run_phase(number: int, max_iterations: int = 1) -> None:
    """Run worker iterations restricted to phase N. The manager starts one per slot.

    Exit codes: 0 phase done (merged) or STOP.md, 1 iterations used / failure / stuck,
    2 bad phase, 3 phase waiting on an unmerged dependency.
    """
    if not os.path.isfile(PROMPT_FILE):
        log(_red(f"Error: prompt file not found at {PROMPT_FILE}"))
        sys.exit(1)
    preflight()
    try:
        phase, phases = find_phase(number)
    except HelperError as exc:
        log(_red(f"Error: {exc}"))
        sys.exit(exc.code)
    done = {p.number for p in phases if p.is_done}
    waiting = [d for d in phase.depends_phases if d not in done]
    if waiting:
        log(_yellow(f"Phase {number} waits on unmerged phase(s) {waiting}."))
        sys.exit(3)
    if not phase.has_pending_tasks:
        log(_yellow(f"Phase {number} has no [ ] or [~] tasks."))
        sys.exit(1)
    log(_bold(_magenta(f"=== Phase {number} worker: up to {max_iterations} iteration(s) ===")))
    code, msg = _run_phase_loop(phase, max_iterations)
    log(msg)
    sys.exit(code)


def cmd_parallel(max_phase_iterations: int = 20) -> None:
    """Run independent phases in parallel, then proceed to dependent phases.

    Repeats until all phases are done or STOP.md appears.
    """
    now = datetime.now(timezone.utc).astimezone()
    log(f"=== Parallel execution started at {now.strftime('%a %b %d %I:%M:%S %p %Z %Y')} ===")

    if not os.path.isfile(PROMPT_FILE):
        log(f"Error: prompt file not found at {PROMPT_FILE}")
        sys.exit(1)

    if os.path.isfile(STOP_FILE):
        log("STOP.md already exists. Remove it to re-run.")
        sys.exit(0)

    if not os.path.isfile(TODO_FILE):
        log(f"Error: todo.md not found at {TODO_FILE}")
        sys.exit(1)

    preflight()

    while True:
        if os.path.isfile(STOP_FILE):
            log("STOP.md detected. All done.")
            sys.exit(0)

        phases = parse_phases(TODO_FILE)
        runnable = get_runnable_phases(phases)

        if not runnable:
            # Check if all phases are complete
            all_done = all(p.is_done for p in phases)
            if all_done:
                log("All phases complete.")
                sys.exit(0)
            else:
                blocked = [p for p in phases if p.has_pending_tasks]
                log(f"No runnable phases. Blocked phases: {[str(p) for p in blocked]}")
                sys.exit(1)

        if len(runnable) == 1:
            # Single phase — run sequentially (no subprocess overhead)
            log(f"Running single phase: {runnable[0]}")
            code, msg = _run_phase_loop(runnable[0], max_phase_iterations)
            log(msg)
            if code != 0:
                sys.exit(1)
        else:
            # Multiple independent phases — run in parallel
            log(f"Running {len(runnable)} phases in parallel:")
            for p in runnable:
                log(f"  - {p}")

            with ProcessPoolExecutor(max_workers=len(runnable)) as executor:
                futures = {
                    executor.submit(_run_phase_loop, phase, max_phase_iterations): phase
                    for phase in runnable
                }
                for future in as_completed(futures):
                    code, msg = future.result()
                    log(msg)
                    if code != 0:
                        log(f"Phase failed. Stopping parallel execution.")
                        # Cancel remaining futures
                        for f in futures:
                            f.cancel()
                        sys.exit(1)


def cmd_status() -> None:
    """Show phase status, branch info, and what can run next."""
    if not os.path.isfile(TODO_FILE):
        log("No todo.md found.")
        sys.exit(1)

    phases = parse_phases(TODO_FILE)
    if not phases:
        log("No phases found in todo.md.")
        sys.exit(1)

    log("=== Phase Status ===\n")

    completed_numbers = {p.number for p in phases if p.is_done}

    for phase in phases:
        total = len(phase.tasks)
        done = sum(1 for t in phase.tasks if re.match(r"\s*-\s*\[x\]", t))
        blocked = sum(1 for t in phase.tasks if re.match(r"\s*-\s*\[!\]", t))
        in_progress = sum(1 for t in phase.tasks if re.match(r"\s*-\s*\[~\]", t))

        status = "DONE" if phase.is_done else ("STUCK" if phase.is_complete else "PENDING")
        branch_ok = "exists" if branch_exists(phase.branch) else "not created"
        if os.path.isdir(worktree_path(phase)):
            branch_ok += f", worktree {os.path.relpath(worktree_path(phase), PROJECT_ROOT)}"

        deps_met = all(d in completed_numbers for d in phase.depends_phases)
        deps_str = ""
        if phase.depends_phases:
            deps_status = "met" if deps_met else "NOT met"
            deps_str = f"  deps: phase {phase.depends_phases} ({deps_status})"

        skills_str = ""
        if phase.skills:
            skills_str = f"  skills: {', '.join(phase.skills)}"

        log(f"Phase {phase.number} -- {phase.name} [{status}]")
        log(f"  branch: {phase.branch} ({branch_ok})")
        log(f"  tasks: {done}/{total} done, {in_progress} in-progress, {blocked} blocked")
        if deps_str:
            log(deps_str)
        if skills_str:
            log(skills_str)
        log("")

    runnable = get_runnable_phases(phases)
    if runnable:
        log("Runnable now: " + ", ".join(f"Phase {p.number}" for p in runnable))
        if len(runnable) > 1:
            log("  (these can run in parallel)")
    else:
        all_done = all(p.is_done for p in phases)
        if all_done:
            log("All phases complete.")
        else:
            log("No phases can run right now (blocked tasks or unmerged dependencies).")


def cmd_adhoc(question: str) -> None:
    """One-off question about the project, using adhoc_prompt.md for context."""
    if not os.path.isfile(ADHOC_PROMPT_FILE):
        log(f"Error: adhoc prompt not found at {ADHOC_PROMPT_FILE}")
        sys.exit(1)

    prompt = read_file(ADHOC_PROMPT_FILE)
    full_prompt = f"{prompt}\n\n---\n\n**User question:** {question}"

    log("=== Ad-hoc query ===\n")
    exit_code = run_claude(full_prompt)
    if exit_code != 0:
        log(f"Claude exited with code {exit_code}")
        sys.exit(1)


def cmd_create_skill(name: str, description: str) -> None:
    """Create a skill file via the adhoc agent."""
    if not os.path.isfile(ADHOC_PROMPT_FILE):
        log(f"Error: adhoc prompt not found at {ADHOC_PROMPT_FILE}")
        sys.exit(1)

    prompt = read_file(ADHOC_PROMPT_FILE)
    full_prompt = (
        f"{prompt}\n\n---\n\n"
        f"**User request:** create-skill {name} -- {description}"
    )

    log(f"=== Creating skill: {name} ===\n")
    exit_code = run_claude(full_prompt)
    if exit_code != 0:
        log(f"Claude exited with code {exit_code}")
        sys.exit(1)


# ── Entry point ───────────────────────────────────────────────────────────────


def print_usage() -> None:
    print("Usage:")
    print("  python3 00_prompts/loop.py plan                          # Interactive planning session")
    print("  python3 00_prompts/loop.py run [max_iter]                # Sequential execution loop")
    print("  python3 00_prompts/loop.py parallel [max_phase_iter]     # Parallel independent phases")
    print("  python3 00_prompts/loop.py run-phase N [max_iter]        # Worker iterations for phase N only")
    print('  python3 00_prompts/loop.py adhoc "question"              # One-off project question')
    print("  python3 00_prompts/loop.py status                        # Show phase status")
    print('  python3 00_prompts/loop.py create-skill "name" "desc"    # Create a skill file')
    print()
    print("Worker helpers (run the project root's copy by absolute path):")
    print("  python3 00_prompts/loop.py worktree N                    # Ensure phase N's worktree, print path")
    print("  python3 00_prompts/loop.py todo ID STATE [--set k=v] [--drop k]")
    print("        STATE: pending | active | done | blocked | keep   # Update a task line on main + commit")
    print('  python3 00_prompts/loop.py todo-commit "message"         # Commit hand edits to todo.md on main')
    print("  python3 00_prompts/loop.py merge N                       # Merge phase N into main, clean up")
    print()
    print("Global flags:")
    print("  --raw                                         # Raw output (no spinner/formatting)")


def run_helper(command: str, args: list[str]) -> None:
    """Worker helpers print their result on stdout and errors on stderr.
    Exit codes: 0 ok, 1 git failure, 2 usage/state error, 3 waiting (deps unmerged) or merge conflict."""
    try:
        if command == "todo":
            cmd_todo(args)
        elif not args:
            raise HelperError(f"usage: {command} " + ('"message"' if command == "todo-commit" else "PHASE_NUMBER"), 2)
        elif command == "todo-commit":
            cmd_todo_commit(" ".join(args))
        elif not args[0].isdigit():
            raise HelperError(f"phase number expected, got {args[0]}", 2)
        elif command == "worktree":
            cmd_worktree(int(args[0]))
        else:
            cmd_merge(int(args[0]))
    except HelperError as exc:
        print(f"error: {exc}", file=sys.stderr)
        sys.exit(exc.code)


def main() -> None:
    global _raw_mode
    signal.signal(signal.SIGINT, _handle_sigint)
    os.chdir(PROJECT_ROOT)  # raw-mode pty children inherit cwd

    # Extract global flags before parsing commands
    argv = [a for a in sys.argv[1:] if a != "--raw"]
    if len(argv) < len(sys.argv) - 1:
        _raw_mode = True

    if len(argv) < 1:
        print_usage()
        sys.exit(1)

    command = argv[0]

    # Backward compat: bare number → run N
    if command.isdigit():
        cmd_run(int(command))
        return

    if command == "plan":
        cmd_plan()
    elif command == "run":
        max_iter = int(argv[1]) if len(argv) > 1 else 50
        cmd_run(max_iter)
    elif command == "parallel":
        max_iter = int(argv[1]) if len(argv) > 1 else 20
        cmd_parallel(max_iter)
    elif command == "run-phase":
        if len(argv) < 2 or not argv[1].isdigit():
            print("Usage: python3 00_prompts/loop.py run-phase N [max_iter]")
            sys.exit(2)
        cmd_run_phase(int(argv[1]), int(argv[2]) if len(argv) > 2 else 1)
    elif command == "status":
        cmd_status()
    elif command in ("worktree", "todo", "todo-commit", "merge"):
        run_helper(command, argv[1:])
    elif command == "adhoc":
        if len(argv) < 2:
            print('Usage: python3 00_prompts/loop.py adhoc "your question here"')
            sys.exit(1)
        cmd_adhoc(" ".join(argv[1:]))
    elif command == "create-skill":
        if len(argv) < 3:
            print('Usage: python3 00_prompts/loop.py create-skill "name" "description"')
            sys.exit(1)
        cmd_create_skill(argv[1], " ".join(argv[2:]))
    else:
        print(f"Unknown command: {command}")
        print_usage()
        sys.exit(1)


if __name__ == "__main__":
    main()
