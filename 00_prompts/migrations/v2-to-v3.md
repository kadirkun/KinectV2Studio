# Migration: v2.0 -> v3.0

## Version Info
- **From:** v2.0
- **To:** v3.0
- **Date:** 2026-05-15

## Breaking Changes

### 1. Phase branches are now mandatory

**Before (v2):** All work happened on a single branch (or the branch specified in plan.md/objective.md).

**After (v3):** Each phase gets its own git branch named `{type}/{kebab-case-name}` where type is one of `feature`, `bugfix`, `refactor`, `chore`, `docs`. The execution agent creates, works on, and merges phase branches automatically.

> **Note:** earlier v3.0 used the format `ralph/{PREFIX}/phase-{N}`. The current convention drops the `ralph/` prefix and the phase number — branches are now named after what they deliver. The phase number still lives inside `todo.md` for ordering and `{depends-phase:}` references. See `prompt.md` -> Branch Strategy for details.

**Migration steps:**
1. Add `{branch: {type}/{kebab-name}}` to every phase header in `todo.md`. Derive `{type}/{name}` from the phase's intent.
2. Add `{depends-phase: ...}` to phases that depend on other phases completing first.
3. Independent phases (no `{depends-phase:}`) will be eligible for parallel execution.

**Example before:**
```
## Phase 1 -- User Model
```

**Example after:**
```
## Phase 1 -- User Model {branch: feature/user-model}
## Phase 2 -- Email Service {branch: feature/email-service}
## Phase 3 -- Auth Endpoints {branch: feature/auth-endpoints} {depends-phase: 1, 2}
```

### 2. Skills system added

**Before (v2):** No mechanism for persistent operational procedures. Agents forgot project-specific workflows between iterations.

**After (v3):** Skills are project-local runbooks stored in `00_prompts/skills/{name}.md`. They are loaded by the execution agent when referenced via `{skills:}` metadata on phases or tasks.

**Migration steps:**
1. Create `00_prompts/skills/` directory.
2. Identify any recurring procedures the agent has been getting wrong (SSH, Docker, deployment, etc.).
3. Create skill files for each procedure.
4. Add `{skills: name1, name2}` to relevant phase headers or task lines in `todo.md`.

**Skill file format:**
```markdown
<!-- skill: {name} -->
# {Skill Title}

## When
[One-line description]

## Steps
1. [Exact step]

## Rules
- [Hard constraints]
```

### 3. Parallel phase execution support

**Before (v2):** `loop.py run` executed tasks sequentially, one at a time.

**After (v3):** `loop.py parallel` runs independent phases simultaneously. Independent phases (no `{depends-phase:}`) are launched in parallel processes. Dependent phases wait.

**Migration steps:**
- No file changes needed beyond adding `{depends-phase:}` metadata (see change #1).
- Use `python3 loop.py parallel` instead of `python3 loop.py run` for parallel execution.
- Use `python3 loop.py status` to see phase dependency graph and what can run.

### 4. New loop.py commands

**New commands:**
| Command | Purpose |
|---------|---------|
| `python3 loop.py parallel [max_phase_iter]` | Run independent phases in parallel |
| `python3 loop.py status` | Show phase status, branch info, dependency state |
| `python3 loop.py create-skill "name" "desc"` | Create a skill file via the adhoc agent |

**Existing commands unchanged:**
- `python3 loop.py plan` — still works as before
- `python3 loop.py run [max_iter]` — still works as sequential execution
- `python3 loop.py adhoc "question"` — still works, plus new intervention modes

### 5. Adhoc prompt has new intervention modes

**New modes:**
- `create-skill [name]` — Create a new skill file
- `update-skill [name]` — Modify an existing skill file

**Updated modes:**
- `unblock` — Now branch-aware, checks phase dependencies and can fix `{depends-phase:}` metadata

### 6. Execution prompt iteration procedure updated

**Before (v2):** 24-step procedure with branch check at step 4.

**After (v3):** 27-step procedure with:
- Step 3: Branch checkout/creation for phase branch
- Step 4: Skills loading from `{skills:}` metadata
- Step 22: Commit to phase branch (not main)
- Step 24: Merge phase branch to main if last task in phase

### 7. Planning prompt creates skills and behaviors

**Before (v2):** Planning only produced `plan.md` and `todo.md`.

**After (v3):** Planning also creates skill files in `00_prompts/skills/` and behavior files in `00_prompts/behaviors/` when needed.

### 8. Behaviors system added

**Before (v2):** No mechanism for project-wide default policies. Agents had to be told every iteration how to test, what tools to use, etc.

**After (v3):** Behaviors are domain-level default policies stored in `00_prompts/behaviors/{domain}.md`. They define ongoing rules — testing strategy, code style, tooling — that apply to **all tasks** in that domain.

**Key difference from skills:**
- **Skills** = specific procedures for specific operations (HOW to SSH, HOW to merge)
- **Behaviors** = ongoing policies for categories of work (ALWAYS use Playwright, ALWAYS lint with ruff)

**Activation:** The planning agent identifies applicable behaviors from the tech stack and writes `{behaviors: frontend, api, docker}` into `plan.md`. The execution agent loads them at startup and follows them throughout.

**Starter behaviors included:**
| Behavior | Domain |
|----------|--------|
| `frontend.md` | Playwright testing, accessibility, responsive checks |
| `api.md` | Endpoint testing, schema validation, status codes |
| `python.md` | pytest, ruff, type hints, code style |
| `docker.md` | Container build/test workflow, image tagging |

**Migration steps:**
1. Create `00_prompts/behaviors/` directory.
2. Copy or create behavior files for your project's tech stack.
3. Add `{behaviors: domain1, domain2}` to `plan.md` (in a `## Behaviors` section).
4. The execution agent will load these at startup on every iteration.

**Behavior file format:**
```markdown
<!-- behavior: {domain} -->
# {Domain} Defaults

## Applies When
[What kind of work triggers these defaults]

## Rules
- [Ongoing rule]

## Testing
[Default testing strategy]

## Tooling
[Required tools and commands]
```

### 9. Per-task test tasks replaced by Phase Review

**Before (v2):** Every implementation task had a paired test task (`[AUTH-02] Test AUTH-01: ...`). This nearly doubled the task count and tested tasks in isolation.

**After (v3):** Each phase ends with a single **Phase Review** task (`[PREFIX-RN] Phase Review: ... {size: L} {type: review}`). The review runs comprehensive verification of all tasks in the phase together.

**Key changes:**
- No more per-task test tasks — replaced by one review per phase
- The review creates a **feedback loop**: if tasks fail, they're marked `[ ]` with `{review-fix:}` metadata and re-run, then the review runs again
- The review enforces all loaded behavior testing rules (Playwright, pytest, etc.)
- The phase only merges to `main` when the review passes
- After 3 failed review attempts, escalates to `{needs-human:}`

**Review task format:**
```
- [ ] [AUTH-R1] Phase Review: [specific checks for all tasks] {size: L} {type: review}
```

**Feedback loop:**
```
Implementation tasks → Phase Review → failures?
  YES → mark failed tasks [ ] with {review-fix:} → re-run → review again
  NO  → review [x] → merge phase → done
```

**Migration steps:**
1. Remove all per-task test tasks from `todo.md`.
2. Add a Phase Review task at the end of each phase.
3. Move the specific behavioral checks from the removed test tasks into the Phase Review description.
4. Tasks that had `{depends: TEST-TASK}` should drop that dependency (the review handles it).

**Example before (v2):**
```
- [ ] [AUTH-01] Create users table {size: M}
- [ ] [AUTH-02] Test AUTH-01: table has correct columns {size: S} {depends: AUTH-01}
- [ ] [AUTH-03] User model {size: M}
- [ ] [AUTH-04] Test AUTH-03: validates email, hashes password {size: S} {depends: AUTH-03}
```

**Example after (v3):**
```
- [ ] [AUTH-01] Create users table {size: M}
- [ ] [AUTH-02] User model {size: M}
- [ ] [AUTH-R1] Phase Review: table has correct columns and constraints, model validates email, hashes password, rejects invalid input {size: L} {type: review}
```

### 10. Adhoc prompt manages behaviors

**New intervention modes:**
- `create-behavior [domain]` — Create a new behavior file
- `update-behavior [domain]` — Modify an existing behavior file

### 11. Execution procedure expanded with branching paths

**Before (v2):** 24-step linear procedure.

**After (v3):** 28-step procedure with two branches — one for Phase Review tasks, one for implementation tasks:
- Step 2: Load behaviors from `plan.md` `{behaviors:}`
- Steps 7r-11r: Phase Review path (verify all tasks, mark failures, trigger re-runs)
- Steps 7-25: Implementation path (with `{review-fix:}` awareness for re-run tasks)
- Phase merges happen only after Phase Review passes (not after last implementation task)

## Quick Migration Checklist

- [ ] Add `{branch: {type}/{kebab-name}}` to all phase headers in `todo.md` (type ∈ feature/bugfix/refactor/chore/docs)
- [ ] Add `{depends-phase:}` to phases with dependencies
- [ ] Replace per-task test tasks with Phase Review tasks (`[PREFIX-RN] ... {size: L} {type: review}`)
- [ ] Move specific checks from removed test tasks into Phase Review descriptions
- [ ] Create `00_prompts/skills/` directory
- [ ] Create skill files for known operational procedures
- [ ] Add `{skills:}` metadata to relevant phases/tasks
- [ ] Create `00_prompts/behaviors/` directory
- [ ] Add or select behavior files matching the project's tech stack
- [ ] Add `{behaviors: ...}` to `plan.md`
- [ ] Verify prompt version comments are `v3.0`
- [ ] Test with `python3 loop.py status` to verify phase parsing
