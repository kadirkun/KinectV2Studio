<!-- reference: verification -->
# Verification Before Completion

A claim of "done" or "passes" needs evidence from **this** iteration. The next iteration, the Phase Review and the manager all trust what you write in the task file. An unverified PASS sends them in the wrong direction, and the cost shows up several iterations later, where it's hardest to trace.

## The Gate

Before marking a task `[x]`, committing, or writing `Result: PASS`:

1. Identify the command that proves the claim.
2. Run it fresh and in full, in this iteration.
3. Read the output: the exit code and the failure count.
4. Record the command and the relevant output lines under the scenario's `Result:` line in the task file, so the review can re-run it.
5. Only then make the claim.

## What Counts as Evidence

| Claim | Evidence |
|---|---|
| Tests pass | Test command output, exit code 0, count as expected |
| Build succeeds | Build command, exit code 0 |
| Bug fixed | The original failing reproduction now succeeds |
| Regression test works | Red-green: revert the fix and the test fails; restore it and the test passes |
| Endpoint works | A real request and its response body |
| Contract item satisfied | Its `{check:}` command, exit code 0 |
| Subagent succeeded | You read the actual diff or files; a report is not evidence |

## Not Evidence

- "Should work", "looks correct", "passed last iteration". State changes between iterations, so run it again.
- A clean linter, offered as proof that the build or the tests pass.
- A partial run offered as a full one. If you deliberately ran a subset, say which subset.

## Phase Reviews

The Phase Review applies this gate to every task in the phase: it re-runs each proof scenario and records the output. A scenario without recorded evidence is a FAIL.
