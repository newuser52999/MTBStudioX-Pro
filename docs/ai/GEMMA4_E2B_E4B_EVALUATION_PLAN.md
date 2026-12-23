# Gemma 4 E2B vs E4B — MTBStudioX Pro Evaluation Plan

Status: evaluation specification only. No model weights downloaded, no provider enabled, and no hardware benchmark claimed.
Target: Windows 11 / AMD Ryzen AI 9 HX 470 / Radeon 890M (gfx1150) / 32 GB shared UMA.
Constraints: local-first; C++20 and Rust native interfaces; CPU fallback; optional AMD acceleration only after validation; zero CUDA dependency; no automatic downloads, uploads, or paid API calls.

## 1. Purpose

Evaluate Google's Gemma 4 E2B and E4B as optional, lightweight assistant providers for MTBStudioX Pro. They are not replacements for the project's existing native algorithms and are not image, video, audio, or 3D content renderers. Use them for suitable understanding, reasoning, coding assistance, structured tool/function calls, and multimodal input interpretation.

Tier 0 remains existing MTB algorithms. A model is considered only when native code cannot satisfy the task or when evaluation demonstrates a useful quality improvement.

## 2. Verified model facts (reference, not local measurements)

According to the official Google Gemma 4 model cards:

| Property | E2B | E4B |
|---|---:|---:|
| Effective parameters | 2.3B | 4.5B |
| Total parameters including embeddings | 5.1B | 8B |
| Decoder layers | 35 | 42 |
| Context window | 128K tokens | 128K tokens |
| Input modalities | Text, image, audio | Text, image, audio |
| Vision encoder | approximately 150M parameters | approximately 150M parameters |
| Audio encoder | approximately 300M parameters | approximately 300M parameters |

The "E" denotes effective parameters; it is not the total parameter count. The model cards describe video understanding by processing sequences of frames. Treat this as frame-sequence understanding, not video generation. Model outputs are text; do not assume native image, audio, music, video, or 3D generation.

Google-published benchmark figures are reference-only and must not be treated as MTBStudioX Pro or AMD-device results. Record the exact model revision, model-card revision, tokenizer/processor revision, runtime version, quantization and license/terms before any local trial.

## 3. Evaluation tasks

Use a fixed, version-controlled test set with expected outputs and scoring rubrics:

1. **Coding:** C++20 and Rust completion, bug diagnosis, patch suggestions, compile/test success.
2. **Structured tools:** JSON/schema correctness, function selection, argument validity, refusal of unauthorized actions.
3. **Reasoning:** bounded planning, multi-step task decomposition, arithmetic and constraint adherence.
4. **Project understanding:** retrieve relevant symbols/files from supplied, non-sensitive fixture projects; detect unsupported assumptions.
5. **Image understanding:** describe and locate objects in a fixed licensed test image set; measure factual accuracy.
6. **Audio understanding:** transcription/translation tasks using licensed test clips; measure WER/CER and task accuracy.
7. **Video understanding:** sampled-frame question answering on licensed clips; record sampling policy and temporal misses.
8. **Agent workflow support:** plan a workflow, call mocked tools, recover from tool errors, and stop at approval boundaries.

Do not use sensitive project data in external services. Local evaluation fixtures should be synthetic or explicitly approved.

## 4. Hardware and runtime test matrix

Run on the actual target machine when available. First establish a CPU-only baseline. Test AMD iGPU/NPU paths only if a supported runtime explicitly detects the device and passes correctness checks. Do not infer compatibility from the GPU name.

For each model, compare the same supported runtime and equivalent quantization/precision where available. Record unsupported combinations rather than silently substituting a different runtime or precision.

Test:
- Cold start and warm start.
- Short, medium and long prompts (for example 1K, 4K and 16K input tokens).
- Short and longer output limits.
- Text-only, image, audio and sampled-video-frame tasks.
- One request and bounded concurrent requests.
- Model unload/reload and cancellation.
- CPU fallback and device-loss/error fallback.

No model is downloaded by this plan. A user-approved local model file and compatible runtime are prerequisites for execution.

## 5. Metrics

Record raw measurements per run, not just averages:

- Time to first token (TTFT).
- Prompt processing and generation throughput (tokens/second).
- End-to-end latency (p50, p95, p99).
- Peak process RAM and shared-UMA usage attributable to the runtime.
- Model file size on disk (separate from resident memory).
- KV-cache/context memory at each tested context length.
- CPU, GPU and NPU utilisation where reliably measurable.
- Power/energy only where reliable instrumentation exists.
- Task accuracy, code compile/test pass rate, structured-output validity and multimodal error rate.
- Crash, timeout, cancellation and fallback rates.

Report model weights, runtime, KV cache, temporary buffers and host application memory separately. A model fitting into memory is not sufficient: retain an explicit OS, editor, graphics and asset-workload reserve on the 32 GB UMA system.

## 6. Fairness and reproducibility

- Pin model revision, tokenizer/processor revision, runtime build, driver, quantization and all settings.
- Use identical prompts, test data, output limits and scoring rules for both models.
- Record sampling settings and thinking mode; do not compare different configurations as if equivalent.
- Run at least five measured repetitions after warm-up where practical; report median and spread.
- Preserve raw logs, machine configuration, hashes and exact commands.
- Separate vendor-published benchmark scores from locally reproduced scores.
- Do not label small test suites as proof of general capability.

## 7. Routing decision

Proposed routing:
1. Existing MTB native algorithm (Tier 0).
2. E2B for a task when it meets the task-specific quality threshold and memory/latency budget.
3. E4B when E2B fails the quality threshold and E4B's measured improvement justifies its additional resource cost.
4. Another local specialist provider only when both are insufficient.
5. External API only with explicit internet permission, explicit data-sharing approval and cost approval.

Use a task-specific quality threshold. Do not automatically escalate solely because a prompt is long or a larger model exists. Keep Local Native, Local AI and Hybrid modes selectable, with internet permission independent.

## 8. Acceptance gates

A model may be marked **candidate-ready** only after:
- Exact model and runtime licences/terms are reviewed for intended commercial use and redistribution.
- Windows AMD compatibility is demonstrated on target hardware, or the provider is clearly labelled CPU-only/unsupported.
- No CUDA dependency is introduced.
- CPU fallback, timeout, cancellation and unload paths pass.
- Memory reserve is respected during a representative MTBStudioX workload.
- Accuracy and latency meet task-specific thresholds.
- Tool calls cannot bypass permission checks.
- Results are reproducible from recorded revisions and commands.

A passing isolated benchmark does not by itself authorize production integration. Integration requires a separate review and approval.

## 9. Current status

- Specification created.
- Existing model weights were not downloaded.
- No local model inference was run.
- No AMD hardware benchmark was run in this environment.
- No build or CTest result is claimed.
- Next executable step: on the target Windows AMD machine, provision a user-approved model/runtime in an isolated test directory, record hashes and licences, then run the matrix above.

## References

- Google Gemma 4 E2B model card: https://huggingface.co/google/gemma-4-E2B
- Google Gemma 4 E2B instruction model card: https://huggingface.co/google/gemma-4-E2B-it
- Google Gemma 4 E4B instruction model card: https://huggingface.co/google/gemma-4-E4B-it
