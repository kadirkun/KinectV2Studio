<!-- behavior: dev-server -->
# Dev Server Defaults

## Applies When
Any project with a web frontend, API server, or service that can be run locally. Activate this behavior to keep a live development server running so the user can verify changes in real time.

## Rules
- Start the dev server in the background, with its output going to `00_prompts/mem/logs/dev-server-phase-{N}.log`, before you begin implementation work. Never start it in the foreground: it doesn't exit, and the iteration would hang.
- Run it from your phase worktree. Phases can run in parallel, so use port `{base port} + {phase number}` to avoid collisions.
- After starting the server, output the local URL prominently so the user can open it immediately:
  ```
  DEV SERVER: http://localhost:{PORT}
  ```
- If the project supports hot reload / HMR, ensure it is enabled — the user should see changes without manually refreshing.
- If the server crashes or fails to start, fix the issue before continuing with task implementation. A broken dev server blocks real-time verification.
- After completing a UI or API change, explicitly note the URL/endpoint the user can check:
  ```
  VERIFY: http://localhost:{PORT}/path — [what to look for]
  ```
- Stop the dev server you started before the iteration ends. The next iteration is a fresh process and starts its own.
- If the project uses HTTPS locally (self-signed certs), note any browser warnings the user should expect.
- For API-only projects, suggest a quick curl/httpie command the user can run to verify the change.

## Testing
- The running dev server is the primary feedback loop. Use it to verify changes before marking a task complete.
- If the dev server has a health endpoint, hit it after startup to confirm it's running.
- Check the server logs for errors after each change — warnings during development are acceptable, errors are not.

## Tooling
- Use the project's standard dev command (e.g., `npm run dev`, `python manage.py runserver`, `cargo watch`, `go run .`)
- If no dev command exists, identify the entry point and run it with file watching enabled
- For projects with multiple services (frontend + API), start both and note both URLs
- Prefer tools that expose a network-accessible URL (not just localhost) when the user may be on a different machine — use `--host 0.0.0.0` or equivalent
