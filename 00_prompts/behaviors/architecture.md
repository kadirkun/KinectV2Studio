<!-- behavior: architecture -->
# Architecture Defaults

## Applies When
All projects. This behavior defines structural and design principles that apply regardless of language, framework, or domain.

## Rules

### Separation of Concerns
- Each module/file has one clear responsibility. If you can't describe it in one sentence, it's doing too much.
- Business logic must never live in transport layers (HTTP handlers, CLI parsers, event listeners). Handlers call services, services contain logic.
- Keep data access in one place per component (its model or data module), not scattered through handlers. Don't add a repository layer on top of an ORM that already is one.

### Dependency Direction
- Dependencies point inward: handlers → services → repositories → domain models.
- Inner layers never import from outer layers. A service must not import from a route handler.
- Pass external clients (database, HTTP, third-party SDKs) in as arguments where that's what makes the code testable. No DI containers, and no interfaces with a single implementation (see Premature abstraction below).

### Interface Boundaries
- If two modules communicate, make the interface between them explicit (types, schemas, or documented signatures). Interfaces that cross a phase boundary also belong in `mem/contracts.md`.
- Internal implementation details are private. Only expose what consumers need.
- When crossing a system boundary (API, message queue, external service), validate and transform data at the boundary — not deep inside business logic.

### Error Handling
- Fail fast and fail explicitly. Do not silently swallow errors.
- Errors propagate up — low-level code throws/raises, high-level code decides how to handle.
- Use domain-specific error types, not generic ones. `UserNotFoundError` over `Error("not found")`.
- Transport layers translate domain errors to appropriate responses (HTTP status codes, CLI exit codes).

### Configuration
- All configuration comes from environment variables or config files — never hardcoded.
- Sensitive values (secrets, keys, connection strings) must never appear in code or be committed.
- Use sensible defaults for development. Require explicit configuration for production.
- Validate configuration at startup — fail immediately if required values are missing.

### State Management
- Minimize mutable state. Prefer stateless services that receive everything they need as arguments.
- If state is necessary, centralize it (database, cache, store) — don't scatter it across modules.
- Shared mutable state requires explicit concurrency handling (locks, transactions, atomic operations).

### Naming and Structure
- Directory structure mirrors the domain, not the technical layers. `auth/`, `billing/`, `inventory/` over `controllers/`, `models/`, `services/`.
- File names describe what's inside: `user_repository.py` not `helpers.py` or `utils.py`.
- Avoid god files. If a file exceeds ~300 lines, it likely has multiple responsibilities — split it.

## Testing
- Tests follow the same structural principles: one test file per module, test behavior not implementation.
- Integration tests verify boundaries between components. Unit tests verify logic within components.
- Test the contract, not the wiring. If a service returns a result, test the result — don't mock every internal call.

## Anti-Patterns to Reject
- **God objects/files** — one class or file that does everything. Split by responsibility.
- **Circular dependencies** — A imports B, B imports A. Restructure with a shared interface or mediator.
- **Shotgun surgery** — a single change requires editing 10+ files. Indicates poor encapsulation.
- **Leaky abstractions** — internal details (database column names, third-party API shapes) appearing in business logic.
- **Premature abstraction** — creating interfaces, factories, or plugins for things that have only one implementation. Abstract when the second use case appears, not before.
- **Util/helper dumping grounds** — `utils.py` or `helpers.js` that grow unbounded. Move functions to the module that uses them, or create a properly named module.
