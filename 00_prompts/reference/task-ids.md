<!-- reference: task-ids -->
# Task ID Format

Read the `<!-- project: PREFIX -->` comment at the top of `00_prompts/mem/todo.md`.

**Deriving the prefix:** 2-5 uppercase characters from the project name.

| Project Name | Prefix | Example ID |
|---|---|---|
| Auth System | `AUTH` | `AUTH-01` |
| Risk Adjusted | `RISK` | `RISK-01` |
| The Quiet Beyond | `TQB` | `TQB-01` |

**Sub-project separation:** when a project has distinct subsystems, use a compound prefix. This keeps IDs unambiguous when several workstreams share one `todo.md`.

| Project | Sub-project | Prefix | Example ID |
|---|---|---|---|
| Risk Adjusted | API layer | `RISK-API` | `RISK-API-01` |
| The Quiet Beyond | Inventory | `TQB-INV` | `TQB-INV-01` |
| Auth System | OAuth provider | `AUTH-OAUTH` | `AUTH-OAUTH-01` |

**Rules:**
- Reuse a prefix that already exists in `todo.md`. Store prefixes at the top: `<!-- project: AUTH -->` or `<!-- project: AUTH, AUTH-OAUTH -->`.
- Continue numbering from the highest existing number for the prefix, starting at `01` if there is none.
- Phase Reviews are `{PREFIX}-R{phase}` (`AUTH-R2`). Subtasks of a split task are `{ID}a`, `{ID}b`.

**Task line:** `- [ ] [AUTH-01] Description {size: S/M/L} {depends: AUTH-00}`. The full metadata list is in `conventions.md` → Task metadata.

**Task markers:** `[ ]` pending, `[~]` in progress, `[x]` done, `[!]` blocked (with a reason).
