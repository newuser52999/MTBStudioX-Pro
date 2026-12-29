# UNS-08A — Shared Inference Provider Contract

Status: isolated Core contract and focused test added; application integration not performed.

## Purpose
Provide one stable C++20 interface for local model runtimes and explicitly approved remote inference. Native algorithms remain available in every operating mode.

## Operating modes
- Local Native: AI disabled; native algorithms only.
- Local AI: optional local inference; no internet required.
- Hybrid: native algorithms remain active and local AI may assist.
The mode does not implicitly enable internet access.

## Network permissions
Internet is disabled by default. Web research, GitHub access, remote inference and model downloads are independent permissions. Remote inference additionally requires per-request user approval. A global internet switch alone is insufficient.

## Provider interface
IInferenceProvider exposes provider ID, locality, availability and inference. Implementations must authorize and validate requests before dispatch. This contract performs no network requests, model downloads, device detection or model loading.

## Safety and resource rules
- Prompt and context limits are explicit.
- A non-zero caller-provided memory budget is required.
- No automatic downloads or background remote requests.
- Remote data transmission requires permission and request-level approval.
- Native fallback remains the responsibility of the caller/router and must not be represented as model inference.

## Candidate adapters
- FastFlowLM: AMD Ryzen AI runtime candidate; hardware and licence checks remain mandatory.
- llama.cpp: local CPU/GPU inference candidate; backend and licence review required.
- Unsloth: training/fine-tuning workflow candidate, not a runtime inference provider. Exported model compatibility and model-weight licences require separate checks.

## Files
- WindowsNext/Source/Core/intelligence/inference_provider_contract.hpp
- WindowsNext/Tests/intelligence_provider_contract_test.cpp

## Verification
Compile standalone with:
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror WindowsNext/Tests/intelligence_provider_contract_test.cpp -o intelligence_provider_contract_test
./intelligence_provider_contract_test
```
The test must be registered by the GUI/CMake owner; this branch intentionally does not modify CMake or CI. No full application build, hardware inference test or provider adapter is claimed.
