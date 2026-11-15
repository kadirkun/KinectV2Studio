<!-- behavior: api -->
# API Defaults

## Applies When
Any task that creates, modifies, or tests HTTP endpoints, REST APIs, GraphQL resolvers, or RPC services.

## Rules
- Every endpoint must return appropriate HTTP status codes (200, 201, 400, 401, 404, 500 — not just 200 for everything).
- All request input must be validated at the boundary — never trust client data.
- Error responses must follow a consistent format with a message and error code.
- Endpoints must be idempotent where the HTTP method implies it (GET, PUT, DELETE).
- Never expose internal error details (stack traces, SQL errors) in production responses.
- Document every endpoint's request/response schema in the relevant spec file.

## Testing
- Test every endpoint with both valid and invalid inputs.
- Use `curl`, `httpie`, or the project's test framework to verify responses.
- Test these scenarios for every endpoint:
  - Happy path with valid input
  - Missing required fields → 400
  - Invalid field types/values → 400
  - Authentication required but missing → 401 (if auth applies)
  - Resource not found → 404
  - Server error handling → 500 (verify graceful failure)
- For authenticated endpoints, test with valid token, expired token, and no token.
- Verify response body schema matches the spec — don't just check status codes.

## Tooling
- Use the project's existing test framework if one exists (pytest, jest, etc.)
- For manual verification: `curl -v` or `http` (httpie) with full headers
- If the project has an OpenAPI spec, validate it stays in sync after changes
