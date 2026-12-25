# Claude API transport contract

Official endpoint: POST https://api.anthropic.com/v1/messages
API version: 2026-10-21
Headers: Authorization: Bearer (authorized secret), anthropic-version, content-type: application/json. The editor supports direct API keys for accounts that do not need additional workspace headers.
Body: model selected by ModelRouter, max_tokens, messages, stream=false.
Require explicit online and paid-request consent before transport invocation. Never log credentials or prompts. No automatic retries or fallback after a potentially billable request. Reject redirects, enforce TLS verification, bounded response size and timeouts. Map 401/403, 429 and 5xx separately. Preview output before applying to projects.
Sources: https://platform.claude.com/docs/en/api/overview and https://platform.claude.com/docs/en/api/messages
The Qt editor implements this in `WindowsNext/Source/Editor/claude_prompt.cpp`.
The separate native AppShell remains offline. The editor limits the prompt
and suggestion to 16 KiB each, requests up to 512 output tokens, limits the
response to 256 KiB, and aborts after 30 seconds idle or 45 seconds total.
Only complete assistant text is eligible for review. Tests use synthetic
replies and do not spend credits.
