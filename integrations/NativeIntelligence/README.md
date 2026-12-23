# MTB Native Intelligence Engine V1 — routing foundation

Status: first isolated C++20 policy component. This is a working provider-selection foundation, not a complete AI model runtime or creative generation engine.

## Implemented
- Three selectable operating modes: Local Native, Local AI and Hybrid.
- Native algorithm, local model and external API provider classes.
- Task capability matching for coding, reasoning, image, video, audio, 3D, games, movies, bug repair and research.
- Explicit memory, latency and evaluated-quality budgets.
- Licence approval gate.
- Independent internet, private-data-sharing and paid-API approval gates.
- No network calls, model downloads, credentials, model execution or automatic file edits.
- Stable provider ordering: callers provide candidates in preferred order (normally lowest resource cost first).

## Mode semantics
- Local Native: native algorithms only.
- Local AI: prefer an eligible local model; fall back to a deterministic native algorithm if the local model cannot satisfy the request.
- Hybrid: native algorithm first, then local model, then external API only after all required permissions are granted.

External access is not implied by selecting Hybrid. Internet, private-data sharing and paid API permission are separate flags.

## Existing integration overlap
The existing integrations/ClaudeRouter is a provider-specific paid Anthropic model selector. This component does not replace or modify it. It supplies generic capability and consent policy for future providers. Actual provider adapters must separately implement safe transports and model execution.

The existing FastFlowLM integration is a reference-only optional local provider; no FastFlowLM runtime or model weights are bundled here.

## Build and test
cmake -S integrations/NativeIntelligence -B build/native-intelligence -DCMAKE_BUILD_TYPE=Release
cmake --build build/native-intelligence --config Release
ctest --test-dir build/native-intelligence -C Release --output-on-failure

The test is standalone and does not modify WindowsNext CMake, AppShell or CI.

## Not yet implemented
- Provider runtime/transport.
- Model discovery or model downloads.
- Prompt workspace UI.
- Agent scheduler and persistent workflow state.
- EDD benchmark harness and measured provider quality profiles.
- Rust bindings/implementation.
- Production integration with studios or game profiles.

Do not describe those items as completed until implemented and verified.
