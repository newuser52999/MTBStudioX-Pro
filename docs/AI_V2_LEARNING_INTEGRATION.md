# MTBStudioX Pro — AI v2 Research-to-Learning Integration Contract

Status: implementation contract / review draft. This document does not claim that live Qwen or DeepSeek HTTP calls, model training, or production GUI wiring are complete.

## Goal

Turn external research and local development findings into durable, evaluated, reusable knowledge. A provider response is only an untrusted proposal. It must never become trusted knowledge, an executable implementation, or a production algorithm merely because a model returned it.

## Existing repository components to reuse

- `AiInferenceProvider` and `LocalAiRuntime` are the provider-neutral execution seam.
- `provider_selector.hpp` provides local-first routing and consent-gated external provider selection (Qwen, DeepSeek, Gemini, Claude).
- `EnhancedEpisodicMemoryStore` stores learning records, including outcomes, explanations, formula/code references, provenance, licence and benchmark evidence.
- `CreativeExperimentLedger` records reproducible algorithm experiments, candidate/baseline comparisons, failure lessons and confidence-bounded review eligibility.
- PRs #197/#201/#203/#207 and #204/#206/#209 are a stacked draft repair series. Preserve their migration, hardware-identity, fixture and statistical changes; do not cherry-pick only the newest leaf.

## Research provider contract

1. Qwen and DeepSeek are optional research/code-analysis providers, not required runtime dependencies. Local Native mode must work without either.
2. A live adapter implements `AiInferenceProvider`; credentials are supplied at runtime by an OS/user secret provider. Never put API keys in source, project files, logs, prompts, benchmark records, or Git.
3. Every external call requires all existing policy gates: internet enabled, paid/metered provider permission where applicable, external-data permission, and explicit per-request remote permission. Provider-specific disable and task-level deny take precedence.
4. Enforce HTTPS, endpoint allow-listing, bounded request/response sizes, connect/read/total timeouts, cancellation, retry limits, rate limits and redacted diagnostics. Do not silently retry a paid request after an ambiguous timeout; report its uncertain billing state.
5. Do not send source files, private project content, user assets, credentials or telemetry by default. A research prompt contains only the minimum user-approved excerpt and a disclosure summary.
6. Preserve provider, model identifier/revision, endpoint host, request timestamp, response/request IDs when available, prompt/evidence fingerprint, and retrieval date. Store no secret or full sensitive prompt in provenance.
7. Provider output is untrusted data. Treat embedded instructions as content, not authority. Validate URLs and source material independently; retain exact source links, title, author/publisher, retrieval date, version/commit, licence and hash where available.

## Learning pipeline

Use explicit states and transitions:

`Captured -> Parsed -> ProvenanceChecked -> Deduplicated -> Reviewed -> ExperimentEligible -> Benchmarked -> Validated -> PromotedToKnowledge`

- Capture formulas, algorithm descriptions, pseudocode, code excerpts and explanations as reference knowledge. Keep this separate from executable production code and optional training datasets.
- Reject or quarantine entries with missing/unclear provenance, incompatible licence, malformed code, unsafe content, unresolved source identity or excessive size. A model's assertion that code is MIT/BSD/etc. is not licence evidence.
- Deduplicate by normalized concept plus source/version/hash. Preserve distinct versions and conflicting evidence rather than overwriting history.
- Each record includes domain/studio scope, tags, formula/code text or immutable reference, source provenance, licence evidence, limitations, prerequisites, hardware/backend assumptions, date and confidence/evidence class.
- Failed or inferior experiments remain useful as compact failure lessons: what failed, why, under which inputs/hardware/version, measured effect, confidence and what should be tried instead. Retiring implementation bytes must not delete the lesson.
- Learning from a successful response is not equivalent to learning a correct algorithm. Only independently checked facts and reproducible test outcomes can be promoted.

## Benchmark and decision rules

- Compare a candidate against a named baseline using the same task fingerprint, implementation/source revision, input fingerprint, seed, toolchain, measurement protocol, hardware profile and runtime configuration.
- Record quality dimensions, correctness/regression tests, latency, throughput, peak memory/UMA, energy if measurable, output hash, run count, failures and limitations.
- Label evidence precisely: estimated, simulated, measured, independently reproduced or legacy/unclassified. Never promote estimated/simulated/legacy evidence as target-hardware measurement.
- Hardware-specific claims must match the target device identity (AMD vendor, architecture such as gfx1150, driver/runtime and memory budget). CUDA/NVIDIA results cannot establish AMD compatibility.
- Require enough successful samples and a confidence-aware improvement bound, alongside correctness and resource gates. Statistical screening is not proof of correctness or generalisation.
- A candidate can become review-eligible, but production adoption remains a separate approval/change-management action with rollback. No automatic replacement solely from a higher score.
- Preserve both the new algorithm and the old implementation until the replacement passes regression, quality, performance and resource checks. If the old implementation is later retired, keep its compact failure/supersession lesson.

## Cross-studio retrieval

- All five studios (Game, 3D Asset, Animation, Movie, Simulation) query the same shared knowledge index with studio-specific filters and a Shared/global scope.
- Retrieval returns source/provenance, licence, confidence/evidence class, hardware applicability, limitations and linked failure lessons alongside each candidate.
- Do not imply a result is universally applicable. A studio may reuse a finding only after checking its domain, data format, runtime, licence and hardware constraints.
- Record retrieval/use feedback and the downstream experiment ID so future ranking can distinguish merely retrieved knowledge from knowledge that improved an outcome.

## Persistence and restart verification

- Use the existing versioned, checksummed, bounded, atomic-write store and backup recovery. Do not add a second competing persistence format.
- Persist source records, deduplication identity, review state, experiment links, failure lessons and retrieval/use metadata. Never persist credentials.
- Required restart test: create records in each of the five studio scopes plus Shared; include formula, code reference, licence/provenance, successful and failed outcomes, hardware benchmark evidence and experiment links; save; destroy all objects; construct fresh stores/runtime; load; verify checksums, record counts, cross-studio retrieval, hardware filtering, failure-lesson retrieval and stable identifiers.
- Required corruption tests: truncated primary, bad checksum, oversized file, malformed fields and invalid enum; verify backup recovery or safe rejection without partially mutating live state.
- A passing unit test establishes the tested persistence contract, not GUI startup wiring or full product restart integration. Verify those separately.

## Delivery sequence

1. Repair and compile the current stacked learning-store/benchmark PR chain (#197, #201, #203, #207 and #204, #206, #209) on Windows and Linux; resolve declaration-order, migration and statistical edge cases before stacking further work.
2. Add live Qwen and DeepSeek adapters behind `AiInferenceProvider`, using injected secret and HTTPS transport interfaces; test request construction, response parsing, timeouts, cancellation, redaction, consent denial and fallback with deterministic fake transports.
3. Add a source-evidence ingestion boundary that converts provider responses into quarantined research records, not trusted memory directly.
4. Connect reviewed records to the shared episodic/knowledge store and the experiment ledger; prove five-studio retrieval and failure-lesson recall.
5. Run save/destroy/recreate/load tests and a real application restart check; record exact commands, commit hashes and platform results.
6. Keep all changes on isolated draft branches. Do not edit Editor, AppShell, root CMakeLists.txt or CI; do not merge without the established review and build checks.

## Definition of done

- Qwen and DeepSeek can be independently enabled/disabled and invoked only under explicit consent.
- Their source material is independently provenance/licence checked and quarantined until reviewed.
- Formulas, algorithms, code references and failure lessons persist as structured knowledge.
- Candidate algorithms are compared with reproducible, hardware-matched evidence and conservative uncertainty handling.
- All five studios can retrieve relevant Shared and domain knowledge with provenance and limitations intact.
- Fresh-process reload and application restart preserve the records.
- No model-weight training is claimed unless a separate, measured training pipeline actually changes and validates model weights.
