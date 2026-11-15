<!-- behavior: frontend -->
# Frontend Defaults

## Applies When
Any task that touches UI components, web pages, client-side JavaScript/TypeScript, CSS, or user-facing markup.

## Rules
- Every UI change must be visually verified — never assume markup renders correctly.
- Test user flows end-to-end, not just individual components.
- All interactive elements must be keyboard-navigable and have appropriate ARIA attributes.
- Never hardcode viewport sizes — test at mobile (375px), tablet (768px), and desktop (1280px).
- Form inputs must have associated labels, validation feedback, and error states.
- Loading and error states must be handled explicitly — no blank screens.

## Testing
- Use Playwright for frontend testing, so every iteration verifies UI the same way.
- Write tests for every user-facing feature: page loads, navigation, form submission, error states.
- Test both happy path and failure scenarios (network errors, validation failures, empty states).
- After a task that modifies frontend code, run the Playwright tests for the affected pages:
  ```
  npx playwright test tests/path/to/page.spec.ts
  ```
  The Phase Review runs the whole suite (`npx playwright test`).
- If Playwright is not yet installed, install it as the first step:
  ```
  npm init playwright@latest
  ```
- Screenshot comparison for visual regressions when modifying layout or styling.
- Test across browsers: Chromium, Firefox, WebKit (Playwright's default browser set).

## Tooling
- **Playwright** — E2E testing (mandatory)
- **Dev server** — run it in the background (see the `dev-server` behavior if it's active) and verify changes in the browser
- Use the browser's accessibility audit (Lighthouse or axe-core) for any new pages or major UI changes
