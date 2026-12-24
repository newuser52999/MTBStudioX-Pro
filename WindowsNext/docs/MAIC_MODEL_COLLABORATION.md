# MTB Algorithm Intelligence & Collaborative Learning (MAIC)

## Scope
MAIC is a provider-neutral C++20 orchestration contract for independent model reviews of proposed native algorithms. It complements the existing Native Intelligence router, inference-provider contract, benchmark runner, evidence gate, algorithm selector, learning ledger and knowledge retrieval work. It does not duplicate those systems or implement model transports.

## Specialist roles
- **Qwen:** coding, implementation proposals and code review.
- **DeepSeek:** independent mathematical reasoning, defect analysis and optimisation review.
- **Gemma 4:** general reasoning and multimodal/geometry-aware review when the selected runtime supports those inputs.
- **Llama / other approved models:** optional specialist or fallback reviewers.

At most one adapter per model family is counted in a review. This prevents aliases or quantisations of one family inflating consensus. Adapters must preserve exact model ID, version, runtime, licence evidence and request provenance in the caller's evidence/learning records.

## Safety and operating modes
- **Local Native:** zero model calls.
- **Local AI:** local process/loopback adapters only; always offline.
- **Hybrid:** remote review only when internet, remote-inference, per-request and private-data permissions are granted. Paid providers additionally require paid-provider consent.
- Candidate source is inert text. MAIC never compiles or executes candidate source.
- Model output is untrusted advice. It cannot modify source, select production algorithms, delete implementations or approve itself.

## Review readiness
A report becomes ReadyForHumanReview only when:
1. At least two distinct model families approve with caveats.
2. Evidence contains a source revision and evidence reference.
3. At least two independent test runs and two distinct test suites passed.
4. Correctness, sanitizer, benchmark and determinism checks passed.
5. No independent reviewer rejects the candidate.

This is only readiness for human review, not automatic acceptance or production promotion. Existing evidence-ledger and selector components remain authoritative for their respective verification policies.

## Build and test
```sh
cmake -S WindowsNext/Tests/intelligence -B build/maic -DCMAKE_BUILD_TYPE=Release
cmake --build build/maic --parallel
ctest --test-dir build/maic --output-on-failure
```
The target is standalone and does not modify WindowsNext CMake, AppShell, Editor or CI.

## Limitations
No Qwen, DeepSeek, Gemma or Llama model was downloaded or invoked by this contract. No model weights, inference runtime, internet transport, quality benchmark, hardware benchmark or studio GUI wiring is included. Production adapters must enforce transport, credentials, licence, prompt-injection and privacy controls. Review results must be persisted with model/version/provenance by a separately reviewed adapter.


## Trust-hardening follow-up

The MAIC hardening follow-up adds fail-closed validation before reviewer selection and after provider invocation:
- Model family/locality enums, model IDs, task masks and memory estimates are validated.
- Duplicate model IDs are not counted as independent reviewers, even if incorrectly labelled as different families.
- Workload and evidence-reference metadata are bounded before being sent to an adapter.
- Combined response bytes are bounded across summary, risks, suggested tests and model version; the accounting avoids size_t overflow.
- Unknown verdict enum values become abstentions and cannot count toward approval.
- A throwing cancellation callback is treated as cancellation; no further model dispatch occurs.
- Native evidence is explicitly included in each review prompt.

Six additional regression cases cover combined response limits, invalid verdicts, cancellation callback exceptions, evidence forwarding, oversized model IDs and duplicate model IDs. These tests are authored but must be compiled and run in CI before the hardening is considered verified.
