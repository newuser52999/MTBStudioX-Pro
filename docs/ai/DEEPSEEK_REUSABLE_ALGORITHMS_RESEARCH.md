# DeepSeek Research — Reusable Algorithms and Code Patterns for MTBStudioX Pro

Status: research and design review only. No DeepSeek model weights downloaded, no upstream source copied into the product, and no local inference benchmark performed.
Target: Windows 11 / AMD Ryzen AI 9 HX 470 / Radeon 890M / 32 GB shared UMA.
Policy: reuse existing MTB algorithms first; prefer independently implemented, bounded native components; zero CUDA dependency; no automatic downloads, uploads or paid API calls.

## 1. Purpose

Assess DeepSeek research for useful ideas in memory efficiency, attention/cache design, specialist routing, reasoning evaluation, coding agents and automated repair. The goal is to use selected algorithms and engineering patterns—not to deploy a huge model or reproduce DeepSeek's full training stack.

## 2. DeepSeek areas worth studying

### A. Multi-Head Latent Attention (MLA)
DeepSeek-V2/V3 use a compressed latent representation for key/value state to reduce inference KV-cache requirements. The important idea for MTB is to measure whether compact latent state can reduce memory in long-context inference.

MTB action:
- Do not implement a neural MLA block inside the game engine.
- When/if a transformer inference backend is selected, prototype an MLA-capable backend or compatible model format behind the provider interface.
- Compare actual KV-cache bytes, quality, latency and bandwidth against the backend's standard attention.
- Separately apply the general compression principle to MTB's own context store only where it is lossless or quality-tested. Do not lossy-compress project source, deterministic simulation state or asset metadata.

### B. DeepSeekMoE and routed/shared experts
DeepSeek uses sparse expert routing with routed experts and shared experts. This suggests a useful design pattern for MTB's specialist architecture.

MTB action:
- Route a task to a small set of specialist native modules (graphics, physics, audio, 3D, code, tests) rather than invoking every agent.
- Keep a small shared core for common planning, permissions, provenance and result validation.
- Use deterministic capability/constraint routing first; learned routing is optional and must beat the baseline in EDD.
- Bound the number of active agents, queues, memory and retries. Avoid implementing a large neural MoE merely to reproduce the architecture.

### C. Auxiliary-loss-free load balancing
DeepSeek-V3 describes a load-balancing strategy intended to reduce expert-routing imbalance without relying on an auxiliary balancing loss.

MTB action:
- Prototype deterministic queue-load-aware routing with per-agent concurrency caps, starvation prevention, cooldowns and fallback.
- Track queue wait, task completion, resource use and quality by specialist.
- Compare against round-robin and least-loaded routing. Keep only if EDD shows better tail latency and no quality regressions.

### D. Multi-Token Prediction (MTP)
DeepSeek-V3 reports an MTP training objective and discusses speculative/parallel prediction ideas.

MTB action:
- Treat MTP as model-training/inference research, not a generic algorithm that can be pasted into the engine.
- Evaluate speculative decoding only if the chosen inference runtime/model supports a compatible draft/verification path.
- Require exact output verification and measure tokens/sec, acceptance rate, latency and extra memory. Defer if no supported runtime is available.

### E. Reinforcement-learning-based reasoning (DeepSeek-R1)
DeepSeek-R1 describes reasoning behaviours developed through reinforcement learning, with a cold-start stage to improve usability and stability.

MTB action:
- Reuse the evaluation philosophy: explicit tasks, verifiable outcomes, reward signals tied to correctness and tool feedback.
- Build bounded reasoning workflows with intermediate checkpoints, executable tests, critic/evaluator passes and stop conditions.
- Do not treat verbose hidden reasoning text as proof of correctness. Score final answers, patches and tool outcomes.
- Avoid training a foundation model; use native evaluation, optional local models and approved APIs.

### F. Coding-agent workflows (DeepSeek-Coder and R1 distillations)
MTB action:
- Study repository navigation, patch generation, test execution and repair loops.
- Use isolated worktrees/branches, diff review, build/test evidence and rollback.
- Keep model output untrusted: validate paths, commands, arguments, code and permissions before execution.

## 3. Candidate DeepSeek projects/models

| Candidate | Useful research focus | MTB suitability |
|---|---|---|
| DeepSeek-R1 | Verifiable reasoning and RL evaluation | Workflow/evaluation ideas; full model size varies |
| DeepSeek-R1-Distill-Qwen small variants | Smaller distilled reasoning candidates | Benchmark only after checking exact checkpoint and inherited terms |
| DeepSeek-Coder | Code completion and repository repair | Coding benchmark candidate; check exact model licence |
| DeepSeek-V2/V3 | MLA, MoE routing, load balancing, MTP | Architecture research; full V3 is far too large for default local 32 GB UMA deployment |

DeepSeek-V3 is documented as 671B total parameters with 37B activated per token. Active parameters are not total resident weights; it is not a suitable local default for this target. The architecture ideas may still be studied independently.

## 4. Proposed small native prototypes

1. **Bounded Context/Cache Budgeter (C++20/Rust):** account for prompt bytes/tokens, retrieved context, model KV cache estimates and reserved application UMA. Reject or trim only through explicit, deterministic policies; never silently drop safety-critical constraints.
2. **Specialist Agent Router:** choose the smallest eligible set of native modules using task capability, permission, current queue load, resource budget and quality history.
3. **Load-Balanced Agent Scheduler:** weighted least-loaded/deficit-round-robin baseline, bounded concurrency, starvation prevention, deadlines, cancellation and per-agent budgets.
4. **Verifier-Gated Repair Loop:** inspect -> reproduce -> propose isolated patch -> compile/test -> evaluate -> request approval. Never equate generated reasoning with proof.
5. **Speculative Inference Adapter (deferred):** provider-neutral interface for runtimes that expose draft/verify decoding; no custom neural implementation until backend support and measurable benefit are demonstrated.
6. **EDD Benchmark Pack:** identical fixtures for Gemma E2B/E4B, Qwen3.5-2B and eligible DeepSeek small candidates; compare accuracy, compile/test success, structured tool validity, TTFT, throughput, p50/p95 latency, peak RAM/UMA, cache size, timeout and fallback rate.

Before implementing any prototype, inspect existing MTB source and tests. Reuse or extend equivalent modules rather than creating duplicates.

## 5. Licensing and provenance controls

- DeepSeek-R1's official repository states that its code and listed R1 model weights are MIT-licensed and permits commercial use and derivatives. However, distilled variants inherit additional upstream terms: Qwen-derived variants require checking Qwen terms; Llama-derived variants require checking the applicable Llama licence.
- DeepSeek-V3's code repository is MIT, but the repository separately identifies a model licence. Do not assume the code licence automatically covers all model weights, training data or third-party dependencies.
- Older DeepSeek-Coder checkpoints have their own model licence; review the exact checkpoint and its use-based conditions before commercial use or redistribution.
- For every exact source file reused, record upstream URL, immutable commit SHA, file path, SPDX identifier, copyright/notice, modifications, dependencies and attribution in THIRD_PARTY_NOTICES.
- Review source-code, model-weight, dataset and generated-asset rights separately. Do not copy training data, weights or code snippets without explicit provenance and licence review.

## 6. Existing MTB overlap review

A repository-wide GitHub code search on the current development branch did not return files explicitly mentioning DeepSeek. This is not proof that no general AI infrastructure exists. Earlier inspected references include:
- `integrations/FastFlowLM/README.md`: optional AMD local inference provider reference; no full application wiring or Windows target hardware test claimed.
- `integrations/GeometryProviderRegistry/README.md`: provider contract for geometry generation, not a DeepSeek integration.
- `docs/ai/GEMMA4_E2B_E4B_EVALUATION_PLAN.md` and `docs/ai/QWEN_REUSABLE_ALGORITHMS_RESEARCH.md` on the current evaluation branch: common benchmark and research direction.

Inspect implementation files and source inventories before writing new runtime code or a second provider/router.

## 7. Routing policy for MTBStudioX Pro

1. Tier 0: existing MTB algorithms.
2. Tier 1: small deterministic native specialist modules.
3. Tier 2: eligible small local models (Gemma E2B, Qwen3.5-2B, or a suitably small DeepSeek derivative after licence/runtime checks).
4. Tier 3: stronger local model only when task quality needs it and resource budget permits.
5. Tier 4: optional external API only with explicit internet permission, explicit data-sharing approval and cost approval.

Do not route to DeepSeek-V3 locally merely because 37B parameters are activated. The total model weights and runtime memory remain decisive. External API routing is a separate opt-in and must not be confused with local model use.

## 8. Current status and next steps

- Official DeepSeek R1/V3 repositories and technical report reviewed.
- MLA, MoE, load balancing, MTP, RL evaluation and coding-agent concepts mapped to potential native work.
- Added licence caveats for R1 distillations, V3 model weights and older Coder checkpoints.
- No model downloaded, no source copied, no code compiled, no tests run and no AMD hardware benchmark performed.
- Next: inspect existing MTB AI/context/router/agent implementations; select at most one non-duplicate prototype; add a small deterministic test target; benchmark only on the target AMD machine and compare against native baseline plus Gemma/Qwen candidates.

## References

- DeepSeek-R1 repository and licence: https://github.com/deepseek-ai/DeepSeek-R1
- DeepSeek-V3 repository and licence files: https://github.com/deepseek-ai/DeepSeek-V3
- DeepSeek-V3 technical report: https://arxiv.org/abs/2412.19437
- DeepSeek-R1 paper: https://arxiv.org/abs/2501.12948
- DeepSeek-Coder model licence: https://github.com/deepseek-ai/DeepSeek-Coder/blob/main/LICENSE-MODEL
