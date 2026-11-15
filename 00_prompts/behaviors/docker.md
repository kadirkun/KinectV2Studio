<!-- behavior: docker -->
# Docker Defaults

## Applies When
Any task where the project uses Docker for building, testing, or deployment.

## Rules
- Always build and verify the image after any code change that affects the container.
- Use multi-stage builds to keep production images small.
- Never store secrets in the image — use environment variables or mounted secrets.
- Pin base image versions (`python:3.12-slim`, not `python:latest`).
- Include a `.dockerignore` that excludes `.git`, `node_modules`, `__pycache__`, `.env`, and other non-essential files.
- Health checks must be defined in the Dockerfile or compose file.
- If docker-compose is used, all services should be startable with a single `docker compose up`.

## Testing
- After any change to Dockerfile or dependencies, rebuild and verify:
  ```
  docker build -t {project}:{tag} .
  docker run --rm {project}:{tag} {health-check-command}
  ```
- Run the project's test suite inside the container to verify the build is correct:
  ```
  docker run --rm {project}:{tag} {test-command}
  ```
- For compose-based projects, verify the full stack:
  ```
  docker compose up -d
  docker compose ps   # all services healthy
  docker compose logs  # no startup errors
  ```

## Tooling
- **docker build** — image building
- **docker compose** — multi-service orchestration (if applicable)
- Tag images with git SHA for traceability: `docker build -t {project}:$(git rev-parse --short HEAD) .`
- Use `docker image prune` periodically to clean up dangling images
