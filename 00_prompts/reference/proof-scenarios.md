<!-- reference: proof-scenarios -->
# Proof Scenarios

Define 2-5 scenarios before implementing. Each: **Given -> When -> Then**. Include happy path + edge/failure case. Store in task file.

After implementing: execute all scenarios, record PASS/FAIL. All must pass. If a scenario reveals a missing requirement -> update spec, add scenario.

```
## Proof Scenarios -- [Task ID]
1. Happy path -- Given: [X] / When: [Y] / Then: [Z] / Result: PASS|FAIL
2. Edge case -- [desc] -- Given: [X] / When: [Y] / Then: [Z] / Result: PASS|FAIL
```
