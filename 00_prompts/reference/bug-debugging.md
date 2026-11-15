<!-- reference: bug-debugging -->
# Bug Debugging: Narrow-Down Technique

When working on a bug-fix task, use the **narrow-down** approach:

```
1. REPRODUCE: Confirm the bug exists. Define the exact failure (input -> expected -> actual).
2. HYPOTHESIZE: List 2-3 most likely root causes based on the symptoms.
3. BISECT: Narrow the scope by half each step:
   - Which component? (check boundaries first)
   - Which function? (add targeted logging or assertions)
   - Which line/condition? (isolate the exact trigger)
4. VERIFY: Confirm the root cause by showing that fixing it resolves the failure.
5. FIX: Apply the minimal fix. Do not refactor surrounding code.
6. REGRESSION: Ensure the fix doesn't break existing tests.
```

Do NOT shotgun-debug (changing multiple things hoping something works). Do NOT add broad try/catch to suppress errors. Each step should halve the search space.

Record the narrow-down trace in the task file under `### Challenges & Resolutions`.

## Three-Strikes Rule

Count your fix attempts. If three fixes have failed, **stop fixing and question the architecture**.

```
Attempt 1 fails -> return to step 1, re-analyze with new evidence
Attempt 2 fails -> same
Attempt 3 fails -> STOP. Do not attempt fix #4.
```

When you hit three strikes, the pattern is no longer "wrong hypothesis" — it's "wrong architecture". Signs:

- Each fix reveals a new problem in a different place.
- Fixes require "just a bit more refactoring" to land.
- Each fix creates new symptoms elsewhere.

Mark the task `[!] {needs-human: 3 fix attempts failed, suspect architectural issue -- [short summary]}` and stop. The task file's `### Challenges & Resolutions` section must list all three attempts and why they failed, so the human (or the next iteration) can see the pattern.

## Multi-Component Evidence

When the failure crosses component boundaries (CI -> build -> deploy, API -> service -> DB), **add diagnostic logging at every boundary in one pass** before proposing any fix. Run once, read all the logs, identify which boundary actually breaks. Then narrow down inside that component.

Guessing which component is broken without boundary evidence is shotgun debugging in disguise.
