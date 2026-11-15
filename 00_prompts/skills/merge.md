<!-- skill: merge -->
---
name: merge
description: Use when a Phase Review has passed and its phase branch must merge into main, or when `loop.py merge` exits with a conflict
---

# Merge Phase Branch to Main

## When
A Phase Review passed (every task in the phase verified), and the phase branch has to land on `main`.

## Steps
1. In the phase worktree, make sure everything is committed: `git status --short` prints nothing.
2. From the project root, run `python3 {ROOT}/00_prompts/loop.py merge {N}`.
   It takes the repo lock, pulls `main`, discards branch edits to `todo.md`, merges with `--no-ff`, pushes, and removes the worktree and the branch.
3. Exit code 0: run `loop.py todo {REVIEW-ID} done --drop review-attempt`. Done.
4. Exit code 3 (conflict):
   1. `cd` into the worktree.
   2. `git merge main`.
   3. Resolve each conflict, keeping the intent of both sides.
   4. Re-run the full test suite and the behavior-mandated tests.
   5. Commit.
   6. Go back to step 2.
5. If a conflict's right resolution isn't clear (both sides changed the same logic in incompatible ways), don't guess: `loop.py todo {REVIEW-ID} blocked --set "needs-human=merge conflict in <files>"`.

## Rules
- Never merge by hand in the root, and never check out another branch there. The root stays on `main` for every parallel worker.
- Never resolve a conflict with `-X ours` / `-X theirs`, and never delete one side's changes to make tests pass.
- Mark the review `[x]` only after the merge succeeded. Dependent phases start as soon as it's `[x]`.

## Failure Modes
- Running the worktree's own `loop.py` (`python3 00_prompts/loop.py` from inside `.worktrees/`) refuses to run. Use the root's copy by absolute path.
- Removing the worktree removes your shell's working directory, so run `merge` from the root.
