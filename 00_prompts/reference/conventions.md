<!-- reference: conventions -->
# Shared Conventions

This file contains definitions shared across all Ralph Loop prompts (execution, planning, ad-hoc).

## File Structure

```
{project root}            # always on `main`; never switch its branch
├── .worktrees/{branch}/  # one git worktree per active phase, on the phase branch (not committed)
└── 00_prompts/
├── loop.py               # Loop driver + worker helpers (worktree, todo, todo-commit, merge, run-phase) — see below
├── loop.log              # loop.py output log (not committed)
├── objective.md          # Project goal and high-level requirements
├── prompt.md             # Execution loop prompt
├── planning_prompt.md    # Planning agent prompt (used for initial planning)
├── adhoc_prompt.md       # Ad-hoc intervention prompt (error mitigation, user corrections)
├── manager_prompt.md     # Manager: runs the loop one iteration at a time, audits, intervenes
├── STOP.md               # Created in the root when the loop is complete (not committed)
├── migrations/           # Version migration instructions (v1-to-v2.md, v3.0-to-v3.1.md, etc.)
├── reference/            # Shared definitions referenced by all prompts
│   └── conventions.md    # This file
├── skills/               # Reusable operational procedures (project-local runbooks)
│   └── {name}.md         # One skill per file — exact steps the agent must follow
├── behaviors/            # Default behavioral policies by domain (frontend, api, python, etc.)
│   └── {domain}.md       # Rules and defaults that apply project-wide when activated
└── mem/
    ├── plan.md           # Architecture document: overview, components, data flow, decisions
    ├── todo.md           # Phased task list — lives on main ONLY, changed via loop.py todo/todo-commit
    ├── contracts.md      # Per-phase requires/provides (multi-phase plans only) — written by planning
    ├── memory.md         # Index: Techniques + Spec Index (~100 lines, cap 200). Recent work = git log
    ├── tasks/{TASK-ID}.md  # Per-task file: spec + proof scenarios + completion report
    ├── specs/{name}.md   # Component knowledge — the current state of each component, kept in sync with code
    ├── progress/phase-{N}.md  # Worker: live progress of the current iteration, in the root (not committed)
    ├── logs/             # Worker: output of long-running commands (not committed)
    ├── manager_log.md    # Manager: one entry per iteration (audit + actions)
    ├── prompt_notes.md   # Manager: observations for improving the prompts
    └── manager/          # Manager: iter-{NNN}.log raw iteration output, worker.pid, remote.md (CloseLoop binding)
```

`todo.md` is shared by every phase, so it lives on `main` only. Everything else under `mem/` travels with the phase branch and merges with it. `loop.py` adds the not-committed paths to `.git/info/exclude` itself.

## Branches, Worktrees and loop.py Helpers

Every phase has a branch (`{branch:}` on its header) and, while active, a worktree in `.worktrees/`. Agents call these helpers through the **root's** `loop.py`, by absolute path. They serialize on a file lock, so parallel workers can't race on the `main` checkout.

| Command | Does | Exit codes |
|---|---|---|
| `loop.py worktree N` | Ensures phase N's worktree exists (creates the branch from `main` when its `{depends-phase:}` phases are done) and prints its path | 3 = dependency not merged |
| `loop.py todo ID STATE [--set k=v]... [--drop k]...` | Sets the marker (`pending`, `active`, `done`, `blocked`, `keep`) and metadata on one task line, then commits it to `main` | 2 = no or ambiguous task line |
| `loop.py todo-commit "msg"` | Commits hand edits to `todo.md` on `main` | |
| `loop.py run-phase N [max_iter]` | Runs worker iterations restricted to phase N (adds an `## Assignment` block naming the phase and its worktree). The manager starts one per parallel slot | 0 = phase merged, 1 = iterations used up (normal) or stuck, 3 = dependency not merged |
| `loop.py merge N` | Merges phase N into `main` (`--no-ff`), pushes, and removes the worktree and branch. Discards branch edits to `todo.md` | 3 = conflict, resolve in the worktree |

## Precedence

When instructions conflict, the more specific one wins:

1. The task line and its `{review-fix:}` / `{manager-note:}`
2. Skill steps (`{skills:}`)
3. Behavior rules (`{behaviors:}`)
4. `philosophy.md` defaults
5. Generic guidance in the prompts

If two sources at the same level conflict, block with `needs-human=conflicting instructions: <a> vs <b>` instead of picking one.

## Skills

Skills are project-local operational procedures stored in `00_prompts/skills/`. They solve the problem of agents forgetting project-specific workflows between iterations.

### Skill File Format

The canonical format, with frontmatter and the "Use when…" rule, is in `reference/writing-skills.md`. In short: a `name` / `description` frontmatter, then `## When`, `## Steps` (exact commands), `## Rules`, and `## Failure Modes`.

### Skill Loading

- Check the **phase header** for `{skills: name1, name2}` — these apply to all tasks in the phase.
- Check the **task line** for `{skills: name1, name2}` — these are task-specific.
- Task-level `{skills:}` **adds to** phase-level `{skills:}` — it does not replace.
- Follow a skill's Steps as written. Skills exist because the agent got that procedure wrong before, or must get it right the first time.

### Missing Skills

If a referenced skill doesn't exist in `00_prompts/skills/`:
1. Log a warning in the task file.
2. Continue without the skill — do not halt.
3. Add a note: `{needs-human: missing skill file: {name}.md}`.

## Behaviors

Behaviors are project-wide default policies that shape how you work across **all tasks**. Unlike skills (which are per-task procedures), behaviors define ongoing rules for an entire domain — testing strategy, code style, tooling choices, etc.

### Skills vs. Behaviors

| | Skills | Behaviors |
|---|---|---|
| **Scope** | One specific operation | All tasks in a domain |
| **Loaded** | Per-task/phase via `{skills:}` | Project-wide via `plan.md` `{behaviors:}` |
| **Content** | Exact steps to follow | Rules, defaults, and policies |
| **Example** | "How to merge a phase branch" | "Always use Playwright to test UI changes" |

### Behavior File Format

```markdown
<!-- behavior: {domain} -->
# {Domain} Defaults

## Applies When
[What kind of work triggers these defaults — e.g., "Any task that touches frontend code"]

## Rules
- [Ongoing rule that applies to all matching tasks]
- [Another rule]

## Testing
[Default testing strategy for this domain]

## Tooling
[Required tools, commands, or patterns]
```

### Behavior Loading

1. Read `plan.md` for the `{behaviors:}` list (set during planning based on tech stack).
2. Load each behavior file from `00_prompts/behaviors/{domain}.md`.
3. Apply the behavior rules to every matching task. They are project defaults; only a more specific instruction (see Precedence) overrides them.

### Behavior vs. Spec Overlap

Behaviors define **how you work** (process). Specs define **what exists** (state). If a behavior says "always use Playwright for frontend testing" and a spec says "the login page uses React", both apply — the behavior tells you how to test, the spec tells you what to test.

### Missing Behaviors

If `plan.md` references a behavior that doesn't exist in `00_prompts/behaviors/`:
1. Log a warning but do not halt.
2. Note it in the task file: `{needs-human: missing behavior file: {domain}.md}`.

## Contracts

`00_prompts/mem/contracts.md` states what each phase must hand over and what it may rely on. Phases run on separate branches in fresh contexts, so a later phase only sees what an earlier one merged — the contract makes that hand-off explicit and checkable. Planning writes it; workers verify it and record deviations. Single-phase plans have no contracts file.

### Format

```markdown
# Contracts

## Phase 1 -- User Model
requires: none
provides:
  - [C1.1] `app/models/user.py: User(id, email, password_hash, created_at)` {owner: AUTH-02} {check: `pytest tests/test_user.py -q`}
  - [C1.2] `users` table, migration reversible {owner: AUTH-01} {check: `alembic upgrade head && alembic downgrade -1 && alembic upgrade head`}
deviations: none

## Phase 3 -- Auth Endpoints
requires: C1.1, C1.2, C2.1
provides:
  - [C3.1] `POST /login` -> 200 `{token: str}`, 401 on wrong password {owner: AUTH-05} {check: `pytest tests/test_login.py -q`}
deviations: none
```

- **IDs:** `C{phase}.{n}`. `requires:` lists IDs only — each must exist in an earlier phase's `provides:`.
- **`{owner:}`** is the task that delivers the item. **`{check:}`** is one command that exits 0 when the item is satisfied.
- **`deviations:`** — `none` at planning time. Workers append `- [C1.1] {TASK-ID}: was <old>, now <new> — <reason>`.
- `contracts.md` travels with the phase branch, so a consumer sees a provider's deviations once the provider has merged. That's exactly when the consumer's entry gate runs.

### Who may edit what

| Who | May edit |
|---|---|
| Planning | Everything |
| Worker | Its own phase's `provides` lines (only with a matching deviation entry) and `deviations:` |
| Adhoc / user | Everything, annotated `{corrected by user}` |
| Manager | Nothing — audits only |

Nobody deletes a deviation entry.

## Task ID Format

See `00_prompts/reference/task-ids.md` for full details.

Quick reference: `{PREFIX}-{NUMBER}` (e.g., `AUTH-01`), reviews `{PREFIX}-R{phase}`, subtasks `{ID}a`. Read `<!-- project: PREFIX -->` from `todo.md`.

**Task markers:** `[ ]` pending, `[~]` in progress, `[x]` done, `[!]` blocked (always with a `needs-human`, `blocked` or `review-attempt` reason).

**Task metadata** (`{key: value}` on the task line):

| Key | Written by | Meaning |
|---|---|---|
| `size`, `depends`, `skills`, `type: review` | planning | Task shape |
| `needs-human` | anyone | Blocked until a human acts |
| `blocked` | worker | Blocked on something the loop itself should produce (e.g. a contract item) |
| `review-fix` | review | What to fix; cleared on done |
| `review-attempt` | review | How many times the review has failed; at 3, it escalates |
| `split-into` | worker | The task was split; lists the subtasks |
| `manager-note`, `restarted`, `corrected by manager` | manager | See `manager_prompt.md` |
| `corrected by user` | adhoc | The description was corrected by the user |
