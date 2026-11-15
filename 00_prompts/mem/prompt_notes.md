# Prompt Notes

## Working Well
- iter 002: worker isolated an environment failure by reproducing it with the upstream demo (Protonect) before blaming its own code, logged long commands to mem/logs, and blocked with fix options instead of hacking around it.
- Step commits landed as intended (task file → proofs → 2 feat increments → blocker notes).

## Issues

### loop.py § run_claude — headless workers have no permissions
- Seen: 1 — iters 001
- Observation: `claude -p` is launched with no `--permission-mode`/`--allowedTools`; in a fresh project without `.claude/settings.json`, every command needing approval errors and the worker can't mark tasks, commit or build. The worker kept going instead of blocking.
- Suggestion: planning_prompt (or loop.py) should create a project `.claude/settings.json` allowlist (git, `python3 */00_prompts/loop.py`, build/test commands from the selected behaviors), or loop.py should accept a `RALPH_CLAUDE_ARGS` env var. prompt.md Startup could also add: "if `loop.py todo` fails with a permission error, stop and report it in the progress file".

### manager_prompt.md § Cycle step 2 — `$!` / pgrep may capture the wrong PID
- Seen: 1 — iters 001
- Observation: capturing the PID via pgrep right after `nohup … &` picked a short-lived process, so the watcher reported "exited" immediately.
- Suggestion: keep `echo $! > worker-p{N}.pid` in the same shell command as the `nohup` line (as the prompt shows) and verify with `ps -p` that it's `loop.py run-phase`.

### manager_prompt.md / loop.py § worktree path — slash vs dash
- Seen: 1 — iters 001
- Observation: prompt says `.worktrees/{branch}`; loop.py creates `.worktrees/feature-kinect-viewer` (slashes → dashes).
- Suggestion: say "the path `loop.py worktree N` prints" instead of `.worktrees/{branch}`.

### prompt.md § Progress Reporting — invented timestamps
- Seen: 5 — iters 002, 004, 005, 009, 020
- Observation: (004, 005) the progress file stayed at the 'task file' step while the code, tests and commits moved on — updated only at start and end. (002) the worker wrote clock times (16:10, 16:20, 16:25) that were ~30 min ahead of real time; the iteration ended 15:54. It never ran `date`.
- Suggestion: "Get times from `date +%H:%M`; never estimate them." and tie the progress update to each step commit: "every step commit is followed by a one-line progress update".

### prompt.md § Phase Review R3 — one notes commit for all tasks
- Seen: 2 — iters 007 (3 commits for 4 tasks), 013 (1 commit for 5 tasks)
- Observation: R3 asks for a step commit per re-checked task; reviews batch them. Harmless for short reviews.
- Suggestion: relax to "commit review notes at least every 2 tasks", or drop the per-task rule for reviews under ~10 min.

### manager_prompt.md / prompt.md § parallel slots — exclusive hardware
- Seen: 1 — iters 018/020
- Observation: two parallel phases both open the single Kinect (libusb exclusive). It worked because their live runs didn't overlap; otherwise one gets "device busy" and may wrongly block or fail a review.
- Suggestion: add a `{exclusive: kinect}` phase/skill tag and have loop.py hold a named lock (`loop.py lock kinect -- <cmd>`) around hardware runs; or have the manager not run two hardware phases at once.

### planning_prompt.md § Output — permissions per planned task
- Seen: 1 — iters 023
- Observation: the worker allowlist was written for build/test only; a packaging task needs `nix build`/`nix eval`/`nix flake prefetch` and blocked.
- Suggestion: planning should list the commands each phase needs and propose allowlist additions to the user up front.
