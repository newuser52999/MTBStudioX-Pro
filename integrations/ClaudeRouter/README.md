# Optional Claude model routing core for MTBStudioX Pro

Third-party inspiration: https://github.com/claude-opus-55/claude-opus-5-5-free

The upstream project consists of a minimal Python model selector and cost estimator; it does **not** provide free model access, an official API implementation, or credentials. Its MIT licence is copyright (c) 2026 gurpal46. No upstream code has been copied into this independent C++17 routing implementation.

The upstream README's claims on prices/limits are not a substitute for current Anthropic pricing. The [official Anthropic SDK v2.25.0](https://github.com/anthropics/anthropic-sdk-python/blob/v2.25.0/src/anthropic/types/model_param.py) lists the supported IDs. Availability depends on the authorized account. New settings use `claude-opus-5-6` and `claude-sonnet-5-6`. Existing explicit 5.5 IDs remain valid. Users can also select `claude-haiku-5-5`.

## This module
- Disabled by default; explicitly opt in, authorize, and allow potentially paid API requests.
- Fallback is disabled until the user explicitly enables it. Nonfinite quota and threshold inputs never select a model.
- No keys, network requests, hidden proxy, credential handling, model downloads, or auto-payments.
- Safe invalid-input handling; optionally estimate cost from manually supplied rates.
- The router only chooses a model ID. The Qt editor handles consent and dispatch. Anthropic account limits, availability and billing apply.

## Build/test
`cmake -S . -B build -DBUILD_TESTING=ON && cmake --build build && ctest --test-dir build --output-on-failure`

## MTBStudioX Pro integration
The [Qt editor](../../WindowsNext/docs/QT_EDITOR.md#ai-prompt-workspace) uses
the shared model catalog and router. Requests are optional and require
separate consent for each send. Only the editor links Qt Network. The native
runtime and standalone router tests stay independent of the online client.
