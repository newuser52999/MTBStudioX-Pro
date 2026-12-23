# Qwen Research — Reusable Algorithms and Code Patterns for MTBStudioX Pro

Status: research and design review only. No Qwen model weights downloaded, no Qwen source copied into the product, and no local inference benchmark performed.
Target: Windows 11 / AMD Ryzen AI 9 HX 470 / Radeon 890M / 32 GB shared UMA.
Policy: use mathematical and architectural ideas where independently useful; reuse exact source only after file-level licence, provenance, dependency and compatibility review. No CUDA dependency.

## 1. Scope

The request is to reuse useful algorithms, formulas and implementation patterns from Qwen projects—not to install or bundle a large Qwen model. Prioritise small, independently testable components that improve MTB's own native intelligence, prompt workflows, code tools, asset pipelines and model routing.

## 2. Qwen candidates

### Qwen3.5-2B
The official Hugging Face model card identifies a 2B-parameter causal language model with a vision encoder, a hybrid attention layout using Gated DeltaNet and gated attention, and a native 262,144-token context length. The card lists Apache-2.0 for this model. It is a plausible optional small-model benchmark candidate, especially for text + image understanding and prototyping. This does not establish Windows AMD runtime compatibility or local speed.

Model card: https://huggingface.co/Qwen/Qwen3.5-2B

### Qwen3.5 multimodal family
Official Qwen documentation describes a 3:1 hybrid attention stack (three linear-attention Gated DeltaNet layers for each full gated-attention layer) and interleaved text/image/video multimodal training. This is useful architectural research for long-context and visual/video understanding. It is not a video generator. Confirm each specific checkpoint's input modalities rather than assuming the whole family has identical audio support.

Reference: https://huggingface.co/docs/transformers/en/model_doc/qwen3_5

### Qwen3-Coder-Next
The Qwen technical report describes an 80B-total-parameter MoE model with about 3B active parameters per forward pass, trained for coding-agent workflows. Active parameter count is not total memory footprint: the full weights still make this unsuitable as a default low-memory local model for the 32 GB UMA target. Its agent training/evaluation concepts are more relevant than deploying its weights.

Technical report: https://model-cards.github.io/cards/qwen/qwen3-coder-next-tech-report.pdf

## 3. Reusable ideas to evaluate (not blind model cloning)

| Qwen research area | Potential MTB use | Decision |
|---|---|---|
| Gated linear attention / Gated DeltaNet | Bounded-memory long-context state for selected sequence tasks | Research prototype only; compare with simpler attention/retrieval and measure quality |
| Hybrid linear + full attention | Use cheap sequence processing for most tokens and reserve expensive global attention for selected stages | Candidate architecture; do not implement model-scale neural layers unless a real use case justifies them |
| Sparse MoE routing | Route specialist tasks to a small subset of expert modules | Reuse the *routing concept* for MTB native specialist modules; avoid duplicating a neural MoE unless EDD proves value |
| Interleaved multimodal token streams | Unified prompt representation for text + image/frame references | Reuse typed message/asset-event schema; preserve modality metadata and timestamps |
| Video frame sampling / temporal reasoning | Efficient scene summaries, shot detection and prompt-to-video planning | Prototype deterministic keyframe selection + temporal sampling, compare against uniform sampling |
| Agentic coding training and executable feedback | Vibe coding, scaffolding, repair loops and EDD | Reuse workflow/evaluation principles, not Qwen training data or model weights |
| Multi-token prediction | Potential speculative decoding / throughput research | Defer until inference backend exists and correctness-preserving implementation is demonstrated |
| Tool/function calling | Typed API and agent tool contracts | Reuse schema-validation and permission-gated dispatch patterns |

## 4. First native prototypes worth building

1. **Specialist Task Router:** small deterministic C++20/Rust router that classifies task intent, required modalities, quality target, memory budget and permission needs. Route first to existing MTB algorithms; use local models only if needed.
2. **Multimodal Prompt Envelope:** versioned message schema containing text segments, asset IDs, image references, video frame timestamps, audio references, provenance and permission labels. Avoid copying large media into prompt buffers.
3. **Bounded Context Store:** retrieval-first context assembly with token and byte budgets, relevance scoring, recency, source references and deterministic truncation. This may solve much of the practical long-context problem without importing a transformer architecture.
4. **Video Keyframe Sampler:** scene-change + temporal coverage sampling, hard frame-count/pixel budgets, stable ordering and timestamp retention.
5. **Agent Tool Contract:** typed JSON/schema validation, allowlisted tools, argument validation, execution budgets, cancellation, audit log and human approval gates.
6. **EDD Harness:** identical task fixtures for native algorithms, Gemma E2B/E4B and Qwen small candidates. Record task success, exactness, p50/p95 latency, peak RAM/UMA, timeout and fallback rate.

Each prototype must have a standalone test target, deterministic fixtures, memory/latency caps and a clear keep/reject decision. Do not add these as duplicate implementations if an equivalent MTB module already exists; inventory and reuse first.

## 5. Model comparison candidates

| Candidate | Proposed role | Initial decision |
|---|---|---|
| Gemma 4 E2B | Small general/multimodal assistant candidate | Benchmark against Qwen 3.5-2B |
| Gemma 4 E4B | Higher-capacity local assistant candidate | Benchmark only if resource budget permits |
| Qwen3.5-2B | Small vision-language/coding/reasoning candidate | Add to same benchmark matrix |
| Qwen3-Coder-Next | Coding-agent research reference | Do not target as low-memory local default; study workflow/evaluation ideas |

Benchmark only on the target machine with pinned runtime, model revision, quantization, context, prompts and repeat counts. No model should be preferred based solely on published vendor scores.

## 6. Licensing and provenance

- Qwen3.5-2B's model card currently declares Apache-2.0. Preserve the exact model-card revision and licence file if the model is ever downloaded or redistributed.
- QwenLM's older Qwen repository declares its source code Apache-2.0 but explicitly notes that older model-weight licences vary; do not generalise this to every Qwen checkpoint.
- The Qwen3-Coder-Next technical report is a research reference, not permission to copy implementation code or training assets.
- For any exact source reuse, record upstream URL, commit SHA, file path, SPDX identifier, copyright notice, modifications, transitive dependencies and attribution in THIRD_PARTY_NOTICES. Review code and model/data licences separately.
- Prefer independently implemented algorithms from published mathematical descriptions where possible; do not copy weights, datasets, proprietary API code or unlicensed snippets.

## 7. Existing MTB codebase overlap found

The current `claude-physics-development` branch already has integration references for:
- `integrations/FastFlowLM/README.md`: optional AMD local inference provider reference; explicitly says no model weights/binaries vendored and no full app wiring or Windows hardware test.
- `integrations/GeometryProviderRegistry/README.md`: provider contract for geometry-generation workflows; no actual inference is claimed.
- `integrations/ForMesh3D/README.md`: optional external 3D provider adapter reference, not a native generation engine.

These are integration references, not evidence of Qwen being installed or Qwen source already integrated. Avoid creating a second generic model gateway or geometry registry without inspecting the implementation first.

## 8. Execution status and next steps

- Qwen official model and architecture references reviewed.
- Qwen3.5-2B added as a small optional evaluation candidate.
- Qwen architecture patterns mapped to possible native prototypes.
- Existing integration references inspected for overlap.
- No model downloaded; no source code copied; no compile/test run; no AMD benchmark performed.
- Next: inspect actual implementation files behind existing provider references, then inventory native modules before selecting one small prototype. Add Qwen3.5-2B to the same controlled benchmark as Gemma E2B/E4B after the target runtime and model files are explicitly approved.

## References

- Qwen3.5-2B model card: https://huggingface.co/Qwen/Qwen3.5-2B
- Qwen3.5 architecture documentation: https://huggingface.co/docs/transformers/en/model_doc/qwen3_5
- Qwen3-Coder-Next technical report: https://model-cards.github.io/cards/qwen/qwen3-coder-next-tech-report.pdf
- QwenLM Qwen repository and licence notes: https://github.com/QwenLM/Qwen
