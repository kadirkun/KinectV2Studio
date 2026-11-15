# Migration: v1.0 -> v2.0

> **Note:** If migrating directly from v1 to v3, skip section 4 ("Test tasks are mandatory") — it was superseded by Phase Reviews in v3. See `v2-to-v3.md` section 9.

## Version Info
- **From:** v1.0 (unversioned original prompts)
- **To:** v2.0
- **Date:** 2026-05-11

## Breaking Changes

### 1. memory.md is now an index file (~50 lines max)

**Before (v1):** memory.md held Codebase Patterns and Completed Tasks with full details. Could grow to 256KB+.

**After (v2):** memory.md is a small index with three sections:
- **Techniques** -- cross-cutting methodologies only (max 10 entries, 1 line each)
- **Spec Index** -- links to spec files with one-line descriptions
- **Recent Tasks** -- last 10 completed tasks, one-liner linking to task file

**Migration steps:**
1. Read existing `mem/memory.md`
2. Move all "Codebase Patterns" entries that are component-specific into the relevant `mem/specs/{component}.md` file (create if needed)
3. Keep only cross-cutting techniques/methodologies in memory.md under "Techniques"
4. Replace "Completed Tasks" section with "Recent Tasks" — keep only the last 10, one line each with link to task file
5. Add "Spec Index" section listing all spec files
6. Delete `mem/_archive.md` (no longer needed — task files persist)
7. Verify memory.md is under 80 lines

### 2. Spec files are now the primary component knowledge store

**Before (v1):** Spec files were optional living docs. Knowledge often duplicated in memory.md.

**After (v2):** Spec files are mandatory and are the primary store for component-specific knowledge. Updated after every task that changes a component. memory.md only links to them.

**Migration steps:**
1. For each component in the project, ensure a spec file exists at `mem/specs/{name}.md`
2. Move any component-specific patterns from memory.md into the relevant spec file
3. Update each spec's "Last Updated" section

### 3. Task files are enforced for all Standard/Complex tasks

**Before (v1):** Task files were recommended but optional for Standard tasks.

**After (v2):** Task files are required for all Standard and Complex tasks. Must exist before marking `[x]`.

**Migration steps:**
- For completed tasks that lack task files, no action needed (retroactive creation not required)
- Going forward, the execution loop will enforce this

### 4. Test tasks are mandatory for every implementation task

**Before (v1):** Verification tasks were optional for Small objectives and per-task for Medium/Large.

**After (v2):** Every implementation task gets a paired test task. Small objectives may consolidate multiple implementation tasks into one test task.

**Migration steps:**
- Review `todo.md` for implementation tasks without paired test tasks
- Add test tasks where missing: `[PREFIX-XX] Test PREFIX-YY: [specific checks] {size: S} {depends: PREFIX-YY}`

### 5. Ad-hoc prompt is now an intervention tool

**Before (v1):** Ad-hoc prompt was for answering one-off questions.

**After (v2):** Ad-hoc prompt has structured intervention modes: unblock, correct, debug, prune, maintain, add, ask.

**Migration steps:**
- No file changes needed — just use the new prompt

### 6. Bug debugging uses narrow-down technique

**Before (v1):** No specific debugging methodology.

**After (v2):** Bug-fix tasks use the narrow-down technique (reproduce -> hypothesize -> bisect -> verify -> fix -> regression).

**Migration steps:**
- No file changes needed — the execution loop will apply this automatically to bug-fix tasks

### 7. Prompt versioning

**Before (v1):** No version tracking.

**After (v2):** Each prompt file has a version comment at the top: `<!-- ralph-loop: {type} v{X.Y} -->`. Migration files in `00_prompts/migrations/`.

**Migration steps:**
- Already applied if you're reading this file

### 8. _archive.md removed

**Before (v1):** Completed tasks were archived from memory.md to `_archive.md` at 30 entries.

**After (v2):** No archive file. Task files persist forever. memory.md keeps only the last 10 recent tasks as one-liners.

**Migration steps:**
- Delete `mem/_archive.md` if it exists (task files contain all historical data)

## Quick Migration Checklist

- [ ] Prune `mem/memory.md` to ~50 lines (techniques + spec index + recent tasks)
- [ ] Create missing spec files for existing components
- [ ] Move component-specific knowledge from memory.md to spec files
- [ ] Add test tasks for any implementation tasks that lack them
- [ ] Delete `mem/_archive.md` if present
- [ ] Verify version comments in prompt files
