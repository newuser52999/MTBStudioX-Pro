# MTBStudioX Pro — Persistent Knowledge & Algorithm Learning V2

## Scope

This module is the durable reference-knowledge and algorithm-learning layer for Hybrid Intelligence. It complements the existing mtb_ai_intelligence.hpp retrieval/episodic foundation; it does not replace it.

Header: WindowsNext/Source/Core/intelligence/ai_knowledge_learning.hpp

## Three separate layers

1. **Knowledge references** — algorithm descriptions, equations/formulas, source references, provenance, licences, hardware context, benchmark evidence, limitations and match explanations.
2. **Learning records** — outcomes, parameter summaries, metrics, root causes, why an approach failed or succeeded, verification state and deduplicated content identity.
3. **Executable implementations** — remain in separately reviewed source modules. This store never executes code retrieved from knowledge records.

Model weights are not trained or changed by this component. The initial learning loop is retrieval, evaluation, evidence capture, deduplication and feedback.

## Retrieval

EnhancedKnowledgeBase::search_bm25 uses BM25 with k1=1.5 and b=0.75, title-match weighting, optional studio filtering, verified-only filtering and an explanation of matched terms. Shared-domain references can be retrieved across studios.

Knowledge references also support checksummed file persistence, temporary-file staging, backup creation, strict schema validation and backup recovery. Replacement uses the platform's atomic file-replace operation (MoveFileExW with replace/write-through on Windows; rename on POSIX); a failed replacement does not delete the existing primary. Search and load operations return value copies.

## Learning record policy

AlgorithmLearningRecord stores algorithm and profile identity; parameters and formula; success, partial or failure outcome; root cause and human-readable why explanation; named metric and measured value; hardware/backend; verification state; source/provenance/licence and tags.

The canonical FNV-1a64 content ID is derived from substantive content and excludes the mutable record ID. Every variable-width field and tag uses an unambiguous length-prefixed encoding, preventing embedded delimiters or newlines from creating field-boundary collisions. Duplicate content is rejected even if submitted with a different record ID.

The store has a bounded capacity and evidence-ranked admission. Lower-ranked arrivals cannot evict higher-ranked records; within the same tier, replacement requires better quality or a newer tick. Verified failure and success lessons are protected from unverified arrivals. If no retained record is weaker than the incoming record, admission is rejected rather than silently discarding stronger evidence.

An existing unverified candidate can be upgraded with EnhancedEpisodicMemoryStore::promote_verified only when the store was constructed with an application-host-supplied ApprovalVerifier. Without that verifier, promotion is denied by default. The verifier receives a snapshot of the exact candidate plus reviewer, evidence and timestamp, and must authenticate/authorize the approval; exceptions and rejected approvals fail closed. After approval, the store rechecks the candidate's full canonical content, ID, quality score, tick and verification state. This prevents a stale approval from promoting a replacement record whose content hash is unchanged but whose non-hashed metadata changed while the verifier ran. Only an unchanged candidate receives the verification event in provenance and is marked verified. The approval callback must be wired only to a trusted human-review UI/service; model-facing routes must not be able to construct or replace that authority.

## Persistence

Files use a versioned MTBLEARN header and FNV-1a64 payload checksum. Saves stage through .tmp and preserve the prior file as .bak. Loads validate checksum, schema, enums, numeric values, bounds, duplicate IDs and duplicate content IDs before replacing in-memory state. load_from_file_with_backup attempts the backup only after the primary fails validation.

The checksum detects accidental corruption; it is not cryptographic authenticity or protection against a malicious writer. Do not treat a valid checksum as proof of source trust.

## Thread safety

Both knowledge retrieval and episodic record operations protect their containers with mutexes. Returned search/recall values are copies, so callers do not retain references into mutable internal storage.

## Standalone verification

cmake -S WindowsNext/Tests/intelligence/ai_knowledge_learning_standalone -B build/ai-learning
cmake --build build/ai-learning --config Release
ctest --test-dir build/ai-learning -C Release --output-on-failure

The test covers BM25 ranking and repeated-term frequency, title/match explanations, FNV content deduplication, evidence-ranked bounded retention, preservation of verified successes and failures, reviewer-driven promotion of an existing candidate, default-deny promotion without an approval verifier, rejection of verifier-denied/incomplete/repeated promotion and stale approval after concurrent candidate replacement, persistence of verification evidence, atomic replacement and backup preservation, corruption rejection, backup recovery and concurrent readers/writers.

## Not yet integrated

- Qwen / DeepSeek research-source adapters;
- licence and provenance review UI;
- chat/TXT learning task executor;
- full MtbAiEngineV2 facade and AiGuiBridge;
- GUI learning-record browser;
- model-router feedback and algorithm benchmark runner.

External model responses are untrusted research input. They must be source-checked, licence-checked, deduplicated, evaluated and approved before promotion to verified knowledge or executable source.
