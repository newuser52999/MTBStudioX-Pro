# MTBStudioX Pro — Qwen / DeepSeek Algorithm Research Intake V1

## Purpose

Provide a provider-neutral C++20 intake boundary for algorithm research produced by Qwen, DeepSeek, other local models, or a human researcher. It does not make network calls and does not assume either model is installed locally.

Header: \`WindowsNext/Source/Core/intelligence/ai_research_intake.hpp\`

## Learning pipeline

1. A separate provider adapter obtains a response under the current AI mode and privacy policy.
2. The adapter submits a bounded ResearchContribution with provider/model/version/task attribution.
3. Intake forcibly resets source-checked, benchmark-passed, human-approved and licence fields. Model output cannot self-certify evidence or approval.
4. A human reviewer records a primary HTTPS source, licence identifier, licence-evidence URL and an explicit commercial-compatibility classification.
5. A benchmark reviewer records passing benchmark evidence.
6. A named human reviewer explicitly approves promotion using a trusted timestamp.
7. The intake creates a verified knowledge reference in EnhancedKnowledgeBase. Formula and implementation notes are stored as text only; no retrieved code is compiled or executed.

## Licence policy

Unknown, restricted, incompatible and not-applicable licence classifications cannot be promoted as commercially compatible. A model's statement about a licence is never accepted as proof. Reviewers must inspect the primary source and licence evidence. This intake records that decision; it does not replace legal review.

## Safety and integrity

- Qwen/DeepSeek output is untrusted research input.
- HTTPS URLs are required for source and licence evidence; this is syntax validation, not proof that a URL is authentic or authoritative.
- All proposal fields are size-bounded and enums are validated.
- Duplicate proposal content is detected using FNV-1a64 as a local deduplication key; this is not a cryptographic authenticity mechanism.
- Approval requires source review, commercial-compatible licence classification, passing benchmark evidence and human approval.
- Promotion is synchronised against concurrent rejection/review.
- Only research notes and formulas are promoted; code is not executed.
- This module does not download models, invoke Qwen/DeepSeek, perform web searches, or train model weights.

## Verification

Standalone test:
\`WindowsNext/Tests/intelligence/ai_research_intake_test.cpp\`

Build:
\`\`\`sh
cmake -S WindowsNext/Tests/intelligence/ai_research_intake_standalone -B build/ai-research
cmake --build build/ai-research --config Release
ctest --test-dir build/ai-research -C Release --output-on-failure
\`\`\`

The test covers forged model approval claims, invalid URLs, incompatible and unknown licences, missing benchmark evidence, duplicate submissions, successful Qwen/DeepSeek intake, approved knowledge promotion, rejection finality and field-size limits.

## Not yet integrated

- Real Qwen and DeepSeek provider adapters/API clients.
- Provider-neutral routing through MtbAiEngineV2.
- Chat/TXT learning executor and user-visible review queue.
- Persistent serialization of pending research proposals.
- Automatic source fetching, licence inspection and benchmark execution.
- Qt GUI and cross-studio knowledge browser.

Do not describe Qwen or DeepSeek as currently running or actively learning until the adapters, task execution, UI, persistence and tests are integrated and verified.
