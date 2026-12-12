# Claude API transport contract

Official endpoint: POST https://api.anthropic.com/v1/messages
API version: 2026-10-21
Headers: Authorization: Bearer (authorized secret), anthropic-version, content-type: application/json. Workspace header when required.
Body: model selected by ModelRouter, max_tokens, messages, stream=false.
Require explicit online and paid-request consent before transport invocation. Never log credentials or prompts. No automatic retries or fallback after a potentially billable request. Reject redirects, enforce TLS verification, bounded response size and timeouts. Map 401/403, 429 and 5xx separately. Preview output before applying to projects.
Sources: https://platform.claude.com/docs/en/api/overview and https://platform.claude.com/docs/en/api/messages
Status: contract only; live transport and AppShell wiring pending.
