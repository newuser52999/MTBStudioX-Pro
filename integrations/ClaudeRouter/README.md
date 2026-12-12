# Optional Claude model routing core for MTBStudioX Pro

Third-party inspiration: https://github.com/claude-opus-55/claude-opus-5-5-free

The upstream project consists of a minimal Python model selector and cost estimator; it does **not** provide free model access, an official API implementation, or credentials. Its MIT licence is copyright (c) 2026 gurpal46. No upstream code has been copied into this independent C++17 routing implementation.

The upstream README's claims on prices/limits are not a substitute for current Anthropic pricing. Official model IDs verified from https://platform.claude.com/docs/en/models/overview: `claude-opus-5-5` and `claude-sonnet-5-5`.

## This module
- Disabled by default; explicitly opt in, authorize, and allow potentially paid API requests.
- Explicit quota-threshold fallback from Opus 5.5 to Sonnet 5.5, only when user enables it.
- No keys, network requests, hidden proxy, credential handling, model downloads, or auto-payments.
- Safe invalid-input handling; optionally estimate cost from manually supplied rates.
- The router only chooses an API model ID. A separate authorized Anthropic API transport, user consent, billing, usage tracking, errors/rate limits, data privacy, and full Prompt Workspace integration are still required. No free-access claim.

## Build/test
`cmake -S . -B build -DBUILD_TESTING=ON && cmake --build build && ctest --test-dir build --output-on-failure`

## MTBStudioX Pro integration
Connect this INTERFACE target to the existing Universal Prompt Workspace's provider selection when the actual AppShell source tree is available. Keep this provider opt-in and online; retain offline/local AI backends as independently selectable alternatives. Never silently submit private projects to an external service.
