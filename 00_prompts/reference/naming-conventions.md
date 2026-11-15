<!-- reference: naming-conventions -->
# Naming Conventions

Follow project conventions from spec files first. If none exist, use these defaults:

**Files & directories:** Mirror the domain. Group by feature, not by type.
**Functions:** Verb-first, specific. `validateUserEmail` over `check`.
**Variables:** Descriptive at point of use. `remainingAttempts` over `cnt`.
**Booleans:** Prefix with `is`, `has`, `can`, `should`.
**Constants:** UPPER_SNAKE. Name the meaning: `MAX_RETRY_ATTEMPTS` over `THREE`.
**Types/interfaces:** Noun-based, no `I` prefix.
**Test descriptions:** State the behavior: `"rejects expired tokens"` over `"test auth"`.
**Rule:** If you rename something, rename it everywhere — no aliases or re-exports.
