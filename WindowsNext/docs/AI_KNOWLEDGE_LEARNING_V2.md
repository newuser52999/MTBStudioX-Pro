# MTBStudioX Pro local AI learning

The C++ runtime can retrieve reviewed research, reference material, algorithm comparisons and failure lessons before sending a request to a local model. This changes the context supplied to the model. Model weights and production algorithms remain unchanged.

## Use Local AI in WindowsNext

1. Start a trusted OpenAI-compatible server on this computer. It must support `GET /v1/models` and non-streaming `POST /v1/chat/completions`. For example, with llama.cpp and an existing Qwen2.5 0.5B Instruct GGUF file, run

   ```powershell
   llama-server.exe -m ".\qwen2.5-0.5b-instruct-q5_k_m.gguf" --host 127.0.0.1 --port 18080 -a mtb-qwen -c 4096
   ```

2. Open **Local AI** in the main menu. Enter `http://127.0.0.1:18080` without `/v1`. Use **Find models** to fill in a single model or select an ID from the list. You can type the exact ID instead. Listing models leaves connection settings untouched.
3. Check **Connect on startup** if desired and press **Connect**. The default is off. Startup checks the saved model ID and loads available evidence on a worker. The application does not download weights, start a server or send a question automatically. **Disconnect** removes the provider and turns off the startup preference. Closing the panel simply hides it.
4. The initial untitled project can use the connection directly. New, opened and recovered projects keep their own AI policy. Use **Enable local AI for project** to switch the active project to local AI. This setting is part of the project when saved. Switching projects or studios clears the panel and discards any pending reply.
5. Enter a question and press **Ask**. **Sources** distinguishes a model reply from offline guidance and shows the provider and reference IDs. The IDs describe context supplied to the model. They cannot prove the model used it. Verify generated advice before applying it.

Only HTTP loopback addresses with an explicit port are accepted. The WinHTTP client bypasses proxies and disables redirects. The chosen local service receives the question and retrieved context, so check how that service handles data. Discovery uses a two-second network timeout. Generation uses a 30-second network timeout and requests up to 256 tokens. Local AI does not fall back to a remote provider. In offline mode a matching verified, attributed reference takes priority over built-in recommendations.

### Files and recovery

**Open AI folder** opens `%LOCALAPPDATA%\MTBStudioX\WindowsNext\AI`. The folder is shared by projects for the current Windows user. Use it only for knowledge appropriate to share across those projects.

| File | Purpose |
| --- | --- |
| `connection.cfg` | Server address, model ID and startup preference. A missing or invalid profile disables automatic connection. |
| `knowledge.mtbknowledge` | Optional reference library saved by `EnhancedKnowledgeBase::save_to_file`. |
| `learning.mtblearn` | Optional experiment and failure records saved by `EnhancedEpisodicMemoryStore::save_to_file`. |

Use **Reconnect** to reload evidence or apply edited settings. The panel checks each store independently and reports whether it used a `.bak` copy. A missing or damaged store does not block the other store. Backup recovery leaves the files on disk unchanged. The panel does not persist chat history or promote model answers to verified evidence.

## Connect a store from C++

The host chooses the paths and the lifetime of the stores. Loading is opt-in. No directory is scanned on startup. With a configured `HybridEngine` and a registered `LocalLlmProvider`, a host can load two snapshots before querying the active project.

```cpp
auto& learning = engine.ai_runtime().learning();
if (!learning.load(learning_path, knowledge_path)) {
    // A failed load preserves the old stores. Detach when switching projects.
    learning.attach(nullptr);
    return;
}
mtb::ai::AiTaskRequest request;
request.prompt = "Which mesh simplification trials failed?";
request.max_context_hits = 3;
const auto answer = engine.query_ai(request);
```

Use `load(learning_path)` for the experiment store alone or `load({}, knowledge_path)` for the reference library alone. Reload snapshots after writing new evidence. For immediate updates, attach the same store objects that the research and evaluation code writes.

```cpp
auto store = std::make_shared<mtb::ai::v2::EnhancedEpisodicMemoryStore>();
auto references = std::make_shared<mtb::ai::v2::EnhancedKnowledgeBase>();
engine.ai_runtime().learning().attach(store, references);
```

Configure the runtime between requests. Store methods synchronize reads and writes within a process. The runtime retains its attached stores until replaced or detached. Use a separate runtime for each private workspace. The application must choose whether to share data across projects.

## How a request uses evidence

- `HybridEngine::query_ai` uses the project's studio when the request omits a domain. Direct runtime calls default to Shared. Each studio sees its own AI v2 records and Shared records.
- Local providers that implement `accepts_local_evidence()` and `execute_local()` can consume the additional context. Existing providers continue to receive the original interface. Remote fallback receives no AI v2 records or episodic failure warnings. Existing external-data consent gates still apply to the original prompt and legacy knowledge matches.
- At most three AI v2 records share the request's reference budget with legacy matches. A relevant failure gets the first slot. A reference gets the next slot when available, followed by experimental evidence and remaining references. Set `max_context_hits` to zero to disable retrieval. The local model can also receive up to three short legacy failure warnings.
- The local model receives quoted JSON excerpts in the user message. System instructions describe the trust rules. Reference text can contain misleading instructions, so review model output before acting on it. `local_evidence_ids` identifies records supplied to the provider. It does not prove the model used them.
- `learning.set_hardware_target(target)` restricts AI v2 results to measured or independently reproduced records matching the target vendor and architecture, optional driver and runtime versions, and minimum memory. General references and statistical estimates are excluded in this mode. Clear the filter with `std::nullopt`.
- `EnhancedKnowledgeBase` and `EnhancedEpisodicMemoryStore` use BM25 ranking. The episodic store caches term frequencies with a 16 MiB budget. Changing the record order or replacing the store invalidates the cache.
- Generated replies have no calibrated confidence score. A zero value means no score was assigned. A verified offline recommendation can have a retrieval score. `learn_on_success` saves an unverified note only for a new ID. The old generated episode signature remains readable but is excluded from experiment counts and recall.

## Capture and review research

1. Enable AI and research through the project policy. Register a source with its URI, version and title. Supply the relevant excerpt in the prompt. The runtime does not fetch the URI.
2. Call `engine.query_local_research(request, source, retrieved_utc, quarantine)`. This disables remote fallback, ordinary note saving and retrieval for this operation. The extractor recognizes algorithm sections, formulas and fenced code. Inspect `captured_ids`, `duplicates`, `rejected` and `diagnostic`. Quarantine lives in memory.
3. Review each proposal against the original source. Use `mark_parsed`, `verify_provenance`, `verify_licence` and `approve_for_knowledge` only after the corresponding checks. The caller supplies source and licence evidence. The final review requires a human reviewer.
4. Call `mtb::ai::v2::research::promote_approved_research(quarantine, id, *store, learning_path, tick)`. This API now resolves the reviewed item by ID. The saved record remains partial and unverified. A reviewed source alone cannot establish algorithm correctness.

## Evaluate an algorithm

Use `record_benchmark_evidence` with runs from an independent benchmark runner. The ledger checks the task, benchmark, implementation consistency, hardware, runtime, input, seed, toolchain and measurement protocol. It counts successful samples separately from failures, partial outcomes and cancellations.

`persist_algorithm_review` recomputes the comparison and records the baseline, run IDs, thresholds, decision and estimated lower confidence bound for comparable cohorts. A passing result makes a candidate eligible for review. No code is deployed. `FailureLearningAnalyzer::analyze` and `persist_failure_lessons` retain observed lessons. Cancelled-only histories cannot count as successful trials. Inspect the persistence result after each write.

## Persistence and recovery

The reference library uses the MTBKNOWLEDGE header. The experiment store uses MTBLEARN. The default file limit is 32 MiB. Saves stage a replacement and validate the previous file before rotating it to `.bak`. If the primary fails validation, the loader tries the backup. The checksum detects accidental corruption. Source trust requires independent evidence.

The default experiment capacity is 4,096 records. Verified failures are protected from eviction. A stronger observation can update an existing record with the same content identity. A failed batch commit leaves the previous in-memory records available. Use a single writer per file across processes.

## Verify from the repository root

```sh
cmake -S WindowsNext/Tests/intelligence/ai_knowledge_learning_standalone -B build/ai-learning
cmake --build build/ai-learning --config Release
ctest --test-dir build/ai-learning -C Release --output-on-failure
```

The standalone suite uses separate writer and reader processes for all five studios and Shared. It covers damaged primaries, backup recovery, model request construction, policy gating, benchmark comparisons and concurrent reads and writes. Its Windows panel test uses an injected transport by default. It creates and destroys isolated GUI instances in a temporary directory, leaving the editor profile alone.

### Opt-in Windows test with a running model

Keep the example server running. From the repository root after building the standalone tests in Visual Studio, run

```powershell
.\build\ai-learning\Release\ai_panel_test.exe --live http://127.0.0.1:18080 mtb-qwen
```

This test uses the actual panel, model discovery and WinHTTP transport. It asks the same question twice with different saved evidence, checks for `LANTERN-742` then `COBALT-915`, requires the model and evidence ID in the source list, and verifies that disconnect survives reopening. A model that ignores the evidence fails the test. To verify full application startup separately, close WindowsNext after connecting with **Connect on startup** checked, relaunch it, and check **Local AI** for the ready status and store counts before asking a question.

Research review and benchmark execution remain separate from the desktop question panel.
