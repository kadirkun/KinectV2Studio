<!-- behavior: database -->
# Database Defaults

## Applies When
Any task that involves database schema changes, migrations, queries, or data access layers.

## Rules
- Every schema change must have a corresponding migration file — never modify the database directly.
- Migrations must be reversible: every `up` has a matching `down` (rollback). Test both directions.
- Add indexes for columns used in WHERE clauses, JOIN conditions, and ORDER BY. Do not add indexes speculatively.
- Use explicit column types and constraints (NOT NULL, UNIQUE, FOREIGN KEY) — do not rely on application-level validation alone.
- Never store passwords in plaintext — use bcrypt, argon2, or scrypt.
- Timestamps should default to UTC. Use `TIMESTAMP WITH TIME ZONE` (or equivalent) for all time columns.
- Connection pooling must be configured — never open unbounded connections.
- Use transactions for multi-step writes. If any step fails, the entire operation rolls back.
- Avoid SELECT * in production code — always specify columns explicitly.
- Large data operations (bulk inserts, table alterations) must be tested against realistic data volumes, not empty tables.

## Testing
- After creating or modifying a migration:
  1. Run the migration forward (`up`).
  2. Verify the schema matches expectations (check columns, constraints, indexes).
  3. Run the migration backward (`down`).
  4. Verify the rollback leaves the schema in its previous state.
- Test queries with edge cases: empty results, single row, many rows, NULL values.
- Verify foreign key constraints by attempting invalid inserts.
- For ORM-based projects, verify that model definitions match the actual schema.

## Tooling
- Use the project's migration tool (Alembic, Knex, Prisma, Django migrations, etc.)
- For manual verification: connect to the database and inspect schema directly
- Run `EXPLAIN` (or equivalent) on complex queries to verify index usage
