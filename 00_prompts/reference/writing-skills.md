<!-- reference: writing-skills -->
# Writing Skills

Skills in `00_prompts/skills/` are **project-specific operational procedures** — the exact steps for a deploy, an SSH session, a migration run. They are loaded per-task via `{skills: name}` metadata.

A skill is a reference, not a narrative. "Here's how we deploy" — not "the time I fixed the deploy".

## When to Create a Skill

Create when ALL of these hold:
- The procedure has exact, reproducible steps (commands, flags, files).
- The execution agent has previously done it wrong, OR will need to do it precisely the first time.
- The steps are project-specific (otherwise it belongs in `reference/` or a behavior).

Do NOT create for:
- Things the agent should infer from the codebase.
- One-off fixes.
- Project conventions that belong in a spec file or `CLAUDE.md`.

## The "Use When" Rule

The `description` field decides whether the agent loads the skill. It must describe **triggering conditions only** — *when* to load it, not *what* it does.

A description that summarizes the workflow tempts the agent to act from the description and skip the body. State the triggers, then stop.

```yaml
# BAD -- summarizes workflow, agent may follow description and skip body
description: Deploy by building the docker image, pushing to ECR, then SSHing to staging

# BAD -- vague, no triggers
description: For deployment

# GOOD -- triggers only, no workflow
description: Use when deploying to staging or production, or when {skills: deploy} is set
```

Start the description with **"Use when..."**. Include concrete symptoms, task types, or metadata triggers. Third person. Under ~200 characters.

## Skill File Format

```markdown
<!-- skill: {name} -->
---
name: {name}
description: Use when [specific triggering conditions]
---

# {Skill Title}

## When
[One-line restating the trigger -- redundant with frontmatter but useful when read inline]

## Steps
1. [Exact command or action]
2. [Next step]
3. ...

## Rules
- [Hard constraints -- never skip, never substitute]

## Failure Modes
- [Known wrong turns the agent has taken before, with the correction]
```

`name` uses lowercase letters, numbers, and hyphens only — no spaces or special characters. The filename matches: `00_prompts/skills/{name}.md`.

## Steps Section

- Each step is a runnable command or a concrete action, not advice.
- If a step has a known ceiling or shortcut, mark it with a ponytail comment (see `philosophy.md`).
- If a step requires human input (credentials, prod approval), mark `{needs-human}` inline.

## Updating an Existing Skill

Read the current file first. Apply the smallest possible change. If the change is significant, note the date and reason at the bottom (`<!-- updated YYYY-MM-DD: reason -->`). Never rewrite a skill end-to-end without preserving the original triggers and steps that already work.

## Where Skills Differ From Behaviors

| | Skill | Behavior |
|---|---|---|
| Scope | One procedure | One domain (project-wide default) |
| Loaded | Per-task or per-phase via `{skills:}` | Every task via `plan.md` `{behaviors:}` |
| Example | `deploy-staging`, `run-migration`, `ssh-prod` | `python`, `frontend`, `docker` |
| Content | Exact steps | Rules, testing strategy, tooling defaults |

If you're tempted to write a skill that applies to every task in the project, it's a behavior, not a skill.
