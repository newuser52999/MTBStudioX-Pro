# Independent Review: MTB Local LLM Backend

**Review date:** 2026-12-24  
**Reviewed branch:** gemini-development  
**Reviewed commit:** d240ee4efedbc0a7378c742b3f7759a04a3bedf1  
**Primary source:** WindowsNext/Source/Core/local_llm_provider.hpp  
**Related source:** WindowsNext/Source/Core/local_ai_runtime.hpp  
**Related PR:** https://github.com/newuser52999/MTBStudioX-Pro/pull/7

## Scope and limits

This is an independent source-level review of the new local OpenAI-compatible inference adapter (FastFlowLM, Lemonade, llama.cpp and compatible loopback servers). It does not modify the implementation. The existing regression tests use injected/mock HTTP transports; they do not establish that the native Windows WinHTTP transport works against a live server. No claim of a live inference test is made here.

## Positive findings

- The adapter is disabled by default.
- URL parsing rejects non-HTTP schemes, credentials, query/fragment components and non-loopback host strings.
- The native transport explicitly requests no proxy and attempts to disable redirects.
- Request sizes, response sizes, model IDs, token counts, temperatures and timeouts have configured bounds.
- JSON string output is escaped.
- Provider failures can fall back to another local provider and then deterministic offline reasoning.
- External AI is not required for this adapter.

## Findings requiring action

### P1 — Unverified knowledge can be presented to the model as verified facts

**Locations:** local_llm_provider.hpp around build_chat_completion_body() (approximately lines 422–440); local_ai_runtime.hpp around execute() (reasoning request currently sets require_verified_only=false).

The system message says the model should answer using “verified MTB Studio facts”, but the runtime supplies retrieval hits without requiring verified-only results. Knowledge entries marked unverified can therefore be included in the system context under wording that implies they are verified.

**Required correction:**
1. Either request verified-only context for this prompt path, or explicitly label each context item with its evidence state (proposed / tested / verified).
2. Never describe an unverified item as a fact.
3. Delimit retrieved records as untrusted reference data and instruct the model not to follow instructions contained inside those records.
4. Preserve provenance/record IDs in the context so the response can cite its sources.
5. Add tests proving unverified entries are excluded or clearly labelled, and that prompt-like text inside a knowledge record is treated as data.

### P1 — The adapter is not yet wired into normal application startup/configuration

**Evidence:** The integration test manually constructs LocalLlmProvider and calls ai_host.ai_runtime().register_provider(&engine_llm). The provider class itself does not demonstrate persisted user configuration, provider lifetime ownership, startup discovery, or registration in the normal application lifecycle.

**Required correction:**
1. Add a provider factory/registry owned by a stable runtime/service object (avoid storing pointers to short-lived providers).
2. Load approved local endpoint/model configuration at startup.
3. Register and probe enabled providers without blocking the UI thread.
4. Provide explicit enable/disable and model selection controls when AppShell wiring is available.
5. Unregister/stop providers safely during shutdown and project changes.
6. Add lifecycle tests for registration, provider lifetime, restart configuration and failed startup probes.

Do not edit Claude-owned AppShell/Editor files as part of this review task; provide the backend contract and tests first.

### P2 — Provider identity currently conflates model-server transport with execution hardware

**Locations:** LocalLlmConfig::device_provider default and LocalLlmProvider::id() (approximately lines 48–60 and 613).

The adapter reports its configured device_provider as its provider identity. The runtime treats Provider::LocalNpu specially and disables it when NPU detection fails. The default config is LocalNpu, although the local server may actually execute on CPU or GPU and the adapter does not independently verify the server's compute device.

**Required correction:**
- Make CPU the safe default, or require an explicit user-selected execution class.
- Separate “local HTTP model endpoint” identity from “execution device” metadata.
- Do not claim NPU/GPU execution merely because the config says so.
- If a runtime can report its actual backend, capture and validate that capability; otherwise report it as user-configured/unverified.
- Test CPU-only hardware, NPU-absent hardware, and configured GPU/NPU cases.

This matters for MTB's AMD-first target and for PCs without an NPU.

### P2 — WinHTTP safety settings are not fail-closed

**Location:** winhttp_loopback_exchange() (approximately lines 495–505).

The return values from WinHttpSetTimeouts and the call that disables redirects are ignored. If redirect disabling fails, the request may proceed without the intended redirect restriction; if timeout configuration fails, the intended bounded timeout is not guaranteed.

**Required correction:**
- Abort and close all opened handles if setting timeouts fails.
- Abort if disabling redirects fails.
- Keep proxy use disabled.
- Add a Windows integration test with a loopback server that responds with a redirect to a non-loopback URL; verify no second request is made.
- Add timeout and cancellation tests against a deliberately slow loopback server.

### P2 — JSON Unicode escape decoding does not handle UTF-16 surrogate pairs

**Location:** JsonReader::read_string() (approximately lines 227–260).

The parser decodes each \uXXXX independently. A valid non-BMP JSON character is represented by a high/low surrogate pair; emitting each surrogate as a separate three-byte sequence produces invalid UTF-8.

**Required correction:**
- Detect high-surrogate followed by low-surrogate and combine them into one Unicode scalar value.
- Reject unpaired high or low surrogates.
- Add tests for emoji/non-BMP characters, valid BMP escapes, malformed pairs and truncated escapes.
- Confirm round-trip behaviour for model names and generated response text.

### P2 — Retrieved knowledge is not explicitly isolated from prompt instructions

**Location:** build_chat_completion_body().

Retrieved titles, domains and summaries are concatenated into the system message. A user-imported knowledge record can contain instruction-like text. Even with a local model, this can influence the model's behaviour.

**Required correction:**
- Treat knowledge records as untrusted quoted data, not system instructions.
- Include stable record IDs and verification labels.
- State that instructions inside retrieved records must not be followed.
- Keep the actual user request separate from the retrieved reference section.
- Add a prompt-injection regression test using a malicious-looking imported summary.

### P3 — Response body limit arithmetic should be defensive

**Location:** response accumulation loop in winhttp_loopback_exchange() (approximately lines 510–520).

The expression resp.body.size() + avail > req.max_response_bytes is safe under the current validated provider configuration, but the transport function is exposed through a public request struct. Prefer subtraction-based bounds checks to avoid overflow if the transport is called with an unconstrained max_response_bytes.

**Suggested correction:**
- First reject if current size already exceeds the limit.
- Then check avail > max_response_bytes - current_size.
- Treat a successful zero-byte read while data is reported available as an error to avoid an unexpected no-progress loop.
- Add boundary tests for exact-limit, one-byte-over-limit and zero-progress reads.

## Verification still required

Before describing the backend as production-ready, run and record:

1. Windows MSVC /W4 /WX build of the provider and its tests.
2. Native WinHTTP request to a real local FastFlowLM, Lemonade or llama.cpp server.
3. Redirect-to-external-host rejection.
4. Timeout and cancellation behaviour.
5. CPU-only fallback on a machine with no NPU.
6. Unicode response parsing.
7. Verified/unverified knowledge context tests.
8. Prompt-injection handling tests.
9. Application startup/shutdown provider lifecycle tests.
10. Full CMake/CTest and application smoke build when the protected integration path is available.

## Recommended order

1. Fix verified/unverified context labelling and prompt-injection isolation.
2. Make WinHTTP redirect and timeout setup fail-closed.
3. Separate endpoint identity from execution-device claims and use a CPU-safe default.
4. Fix Unicode surrogate handling and response-boundary checks.
5. Add lifecycle registration/configuration without touching protected GUI files.
6. Run native Windows live-server tests.

## Ownership boundary

This review is deliberately documentation-only and is based on d240ee4. It does not change Google's gemini-development branch, PR #7, Codex's evidence-ledger PR #150, or Claude-owned files. Findings should be triaged with the relevant author before implementation to avoid duplicate or conflicting changes.
