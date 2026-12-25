# MTBStudioX Pro local AI learning

The C++ runtime can retrieve reviewed research, reference material, algorithm comparisons and failure lessons before sending a request to a local model. This changes the context supplied to the model. Verified image filters can be enabled separately. The model weights stay unchanged.

## Use Local AI in WindowsNext

### Let the editor start llama.cpp

1. Put the Windows x64 CPU build of `llama-server.exe` and its DLLs in a folder named `LocalAI` beside `MTBStudioX Pro.exe`. Use a trusted installation. The [tested llama.cpp build](https://github.com/ggml-org/llama.cpp/releases/download/b6500/llama-b6500-bin-win-cpu-x64.zip) is b6500. Skip this step if the package already includes the server.
2. Open **Local AI** in the main menu. Select **Start llama.cpp**. The panel suggests `LocalAI\model.gguf` if present. Otherwise use **Browse GGUF** to select a model on a local drive. For the [tested Qwen model](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/9217f5db79a29953eb74d5343926648285ec7e67/qwen2.5-0.5b-instruct-q5_k_m.gguf), allow about 500 MiB of disk space for the weights.
3. Keep **Connect on startup** checked and press **Start** or **Reconnect**. The suggested address is `http://127.0.0.1:18080` and the alias is `mtb-local`. Managed mode accepts only `127.0.0.1` and ports 1024 through 65535. The model ID is an alias starting with an ASCII letter or digit. Further characters can also include dots, dashes and underscores.
4. Wait for **Local AI (ready)**. On future launches the editor starts the server in the background without opening the panel. It waits up to 90 seconds for health checks and then verifies the model ID. It never downloads weights. Automatic study prompts require the separate learning opt-in.
5. **Reconnect** reloads the evidence and reuses a healthy child when its settings match. Closing the panel hides it. **Disconnect** stops the managed server and clears automatic startup. Closing the editor stops its server and preserves the startup choice. **Cancel** during loading stops that launch and clears automatic startup. Clearing **Start llama.cpp** disconnects a configured managed server and switches the saved profile back to manual mode.

The editor uses a Windows job to own the server. It launches a fixed executable without a shell and uses a local GGUF path from your Windows profile. It checks the listener's process ID before sending requests. If the selected port is occupied, choose another port or use the manual connection below. A stopped server can be started again with **Reconnect**. If you move the model, select its new path and reconnect. Some Windows server builds read filenames using a legacy code page. The editor tries a relative path or an equivalent short name. If neither works, use the filename `model.gguf` inside `LocalAI` and select it again.

### Connect to a server you run yourself

Leave **Start llama.cpp** unchecked. Use an OpenAI-compatible server on this PC that supports `GET /v1/models` and non-streaming `POST /v1/chat/completions`. For example, you can run

```powershell
llama-server.exe -m ".\qwen2.5-0.5b-instruct-q5_k_m.gguf" --host 127.0.0.1 --port 18080 -a mtb-qwen -c 4096
```

Enter `http://127.0.0.1:18080` without `/v1`. Use **Find models**, select an ID and press **Connect**. **Connect on startup** reconnects to the service you run. Previous connection profiles remain in this mode. Disconnecting or exiting the editor leaves that service running.

### Ask a question

The initial untitled project can use the connection directly. New, opened and recovered projects keep their own AI policy. Use **Enable local AI for project** to switch the active project to local AI. This setting is part of the project when saved. Switching projects or studios clears the panel and discards any pending reply.

Enter a question and press **Ask**. **Sources** labels each answer as **Verified measurement**, **Model reply** or **Offline guidance**. For model replies, the reference IDs show what the editor supplied to the model. Check generated advice before applying it.

For a direct English question such as “In the verified row streaming study, what was peak output pixel storage in bytes before the improvement?”, the editor can read the saved CPU study without contacting the model. The first lookup replays the experiment on generated images. Each lookup checks the stored outcome, study version, CPU architecture, toolchain, final measurement and test fingerprints. The source line identifies the measurement and its units. Ask about the original and final values separately.

This covers the selected resize and buffer methods, baseline and final channel errors or peak output pixel bytes, and the two sample counts. These are CPU benchmarks on generated images. They say nothing about Radeon frame rate or total system memory. Other questions and lookups without matching evidence use the existing model and offline guidance paths.

Only HTTP loopback addresses with an explicit port are accepted. The WinHTTP client bypasses proxies and disables redirects. The chosen local service receives the question and retrieved context, so check how that service handles data. Discovery uses a two-second network timeout. Generation uses a 30-second network timeout and requests up to 256 tokens. Local AI does not fall back to a remote provider. In offline mode a matching verified, attributed reference takes priority over built-in recommendations.

### Learn from failures and test improvements

After the model is ready, select **Auto-learn**. This turns on local research for the current project and remembers your choice for the initial untitled project on this Windows account. A newly created or opened project still needs its own local AI and research permissions. Select **Results** to see both studies and **Back to chat** to restore the question and answer. **Retest** repeats the studies. Clearing the checkbox stops automatic learning and keeps the existing evidence and the project's registered research sources.

The first run performs two small CPU experiments in a background worker. Each study can send a research prompt to the configured loopback model. The editor searches Shared knowledge for up to two relevant verified references with sources. It also considers one relevant Shared research item that passed the existing review process. Reviewed ideas stay unverified. The prompt includes the synthetic test problem and relevant reference excerpts. It excludes the open image, project files and chat history. External access is off by default. Use a trusted local server.

| Observed problem | Experiment | Required evidence |
| --- | --- | --- |
| Color bleeds across transparent edges or details disappear when shrinking sprites | Compare the editor's bilinear CPU path with point sampling, a box average, binary alpha masking and alpha-weighted area averaging. The model suggests which to try first. | Select on discovery inputs. On 12 other panels, require repeatable output, no channel errors, a failing baseline and a ledger score gain whose 95% lower bound is at least 0.02. |
| A complete output frame exceeds a test memory budget | Ask the model to propose a strip height, then search the permitted row counts. Adjust the calibrated cap for the width of each new image. | Match the original CPU output byte for byte twice on each of 12 held-out shapes. Require at least 25% less output buffer storage on every shape and at most 4,096 bytes per strip. |

The first test checks integer 2× to 5× RGBA8 reduction using a generated corpus. It checks average alpha and alpha-weighted color, rounds halves upward and requires zero color in empty footprints. Each panel has five tiles. The ledger gives the same structural score to equal-shaped outputs and counts both channel accuracy and complete correctness. Timing and memory contribute zero to both quality scores. The statistical bound is a screening rule for these panels. It cannot establish quality on every image.

The second study uses a consumer that accepts rows in order. Storage refers to the logical output pixel buffer, excluding the source, comparison image, allocator, consumer and GPU resources. It does not measure total application RAM. The budget is a small test constraint independent of available memory on the user's machine.

While connected and opted in, a failed resize schedules the quality study and a rejected memory check schedules the strip study. These reproduce related problems on generated data. They do not establish the cause of a particular job failure. Model startup, unexpected server exits and failed model replies are stored as separate observations. Cancellations and discarded image jobs are excluded.

The model can return a method name or a bounded integer. Code and other free text are never run. If the proposal is unusable, the local search uses its own starting point. Missing or invalid proposals cannot verify a method. Only deterministic checks can do that. Study results are scoped to the stated conditions. They become available to future local answers. RowStream remains a buffer experiment. The PNG encoder already writes one row at a time.

On startup and reconnect, the editor checks the study version, CPU architecture, toolchain, model ID and selected research inputs. A new relevant reference or reviewed proposal can trigger another experiment. Unchanged completed studies use the saved results. Use **Retest** if you replace the model behind the same server ID. Identical observations are deduplicated. Proposal records are retained for audit and filtered out of ordinary model recall.

### Apply verified image filters

1. In **Local AI**, start the local model and select **Auto-learn**. The first studies work offline.
2. For online research, choose **Connectivity → Online optional** in the editor, then check **Web sources** in Local AI. The initial untitled project follows the connectivity control immediately. Loaded projects must allow online access in their setup. Checking Web sources also opts that project into local AI research using public sources. A project cannot turn on web access without the account preference.
3. Select **Apply verified**. This account preference works independently of Web sources. Wait for the passing filter names in the panel. Open **Results** for the source status and measurements.
4. Choose **CPU** or **Automatic**. Use **Import image**, set **Custom** dimensions and click **Resize image**. The completion dialog names the filter used. **Export PNG** saves that result. The Direct3D 12 still-image preview prefilters eligible textures on the CPU once before upload. The existing sprite shaders and character animation paths are unchanged.
5. Clear **Apply verified** to restore the original path for subsequent jobs. A job already submitted keeps its captured settings. Resize again to replace a previous result. Clearing **Web sources** stops new retrieval. Clearing **Auto-learn**, disconnecting or switching to a project without research permission also deactivates the filters.

| Filter | Eligibility | Verification before use |
| --- | --- | --- |
| Coverage | Both RGBA8 dimensions shrink, with each reduction at most 5×. Fractional ratios are allowed. | The integer experiment must pass. A separate check subdivides source pixels on 12 additional grids, compares Area Box and bilinear, and requires zero Coverage channel errors and identical replay. |
| AlphaLinear | Both dimensions grow by exactly 2×. | Compare the integer implementation with an independent floating point tent filter on 12 generated images. Require a failing baseline, exact replay, zero errors, identical opacity and unchanged opaque results. |

Both filters weight color by alpha and return straight RGBA8. Color channels are evaluated in the input encoding. The checks measure agreement with these mathematical references. They make no speed, linear-light or universal visual-quality claim. Explicit GPU uses the original shader unless GPU tests also pass. Explicit NPU and unsupported dimensions keep the existing path. Automatic can select the CPU for verified operations. Turning on these filters can change pixel-art appearance and processing time.

The editor repeats render verification in the background on startup, reconnect, retest and the relevant failure study. A saved score cannot select a render path. Failed checks, cancellation or failed evidence writes prevent activation. Successful measurements, implementation versions and input/output fingerprints are saved in the shared evidence store.

### DirectX 12 shader experiments

Choose **GPU tests** in Local AI after enabling **Auto-learn**. Open **Results** to see the model proposal, adapter, shader fingerprint, channel errors and timing. The study also works offline. **Web sources** adds the Microsoft HLSL reference. **Apply verified** controls whether passing results are used. With that setting on, choose **GPU** or **Automatic** for the DirectX 12 still-image preview and PNG resize jobs. The editor keeps the preview output in GPU memory between frames. The same controls enable the live preview study below. Physics, animation timing, CPU and NPU processing keep their existing paths.

The local model proposes Direct or Tiled as the first candidate and an 8×8 or 16×8 thread group for Tiled. These are the only accepted layouts. Unknown replies fall back to Direct first and 8×8. The editor compiles only the embedded HLSL. Neither model responses nor downloaded excerpts provide code, compiler flags, paths or URLs.

| Shader | How it works | Limits |
| --- | --- | --- |
| AreaCS | Sums exact pixel overlaps with opacity-weighted color using integer arithmetic. | Both axes shrink by up to 5×. Divide each input dimension by its greatest common divisor with the output dimension. The product must fit within 65,535 to keep accumulation in range. |
| DirectCS | Reads four clamped neighbors and interpolates opacity and associated color. | Exactly 2× enlargement. |
| TiledCS | Shares input texels across a thread group, including a border. | Exactly 2×. An 8×8 group loads 36 texels for 64 outputs. A 16×8 group loads 60 for 128. |
| QuadCS | A thread reads a 3×3 neighborhood once to produce a 2×2 output block. | Exactly 2× enlargement. |
| HalfCS | Reads one 2×2 block with opacity weighting for each output pixel. | Both dimensions halved exactly. |

A shader must correct a baseline error, agree with an independent reference on 12 generated inputs and repeat exactly. Passing kernels compete separately for outputs up to 131,072 pixels and for larger outputs. The editor tests 129×97 and 512×288 images at double size, then the reverse reductions. After warmup it interleaves seven rounds and checks the pixels. A challenger needs six wins and a median dispatch time below 95% of the incumbent's median. Other supported reductions use AreaCS.

A second comparison times the whole synchronous resize, including transfers, allocations, fence waits and readback. The inputs change each round to expose stale data. Reuse requires seven cache hits, correct pixels, six wins and the same median margin. The editor retains at most one matching set of resources per active plan and caps the estimated payload at 60 MiB. These measurements describe the test workloads on this device. They do not predict every export.

With a connected local model and verified filters active, the editor watches successful resize jobs of the same dimensions and shader. After a cold job and five samples, three consecutive jobs slower than the rolling median by both 50% and 0.5 ms trigger a fresh study. A gap of one minute between jobs starts a new series with a cold job. After a slowdown triggers a study, the monitor waits ten minutes before collecting another series. Only the shader and a general slowdown observation enter the learning record. The monitor keeps dimensions and timings in memory. The existing performance log has its own controls.

A failed kernel or tile layout is excluded from future studies on this adapter and driver. Reuse failures disable reuse. Memory pressure alone does not blacklist a shader. Device loss pauses tuning. Restore the device and choose **Retest** to test blocked paths again. Only successful checks can restore eligibility. A simulated failure in the Windows test exercises restart, fallback and recovery.

The first complete ratio for each layout is stored by adapter description, vendor, device, revision, reported driver and shader version. A subsequent study tries the unmeasured layout. After both have run, a clear historical advantage guides the next experiment. The model also receives the previous numeric ratios. Every activation requires a new run on the current DirectX device and a successful update of the evidence store. Restart, reconnect, **Retest** and an observed resize failure trigger verification. Turning off **GPU tests** clears the live pipelines and retains the records. Turning off **Apply verified** restores original output on subsequent jobs. A completed export stays unchanged.

The default editor excludes Microsoft virtual display adapters and remote or software devices. An explicit test launch with `--verify-dx12-warp` uses Microsoft's software renderer. WARP results are identified separately and cannot establish hardware speed or physical compatibility.

### Live DirectX 12 preview

Use **Auto-learn**, **GPU tests** and **Apply verified** with **Automatic** or **GPU** compute. With performance monitoring enabled, **Local AI → Results** displays the current strategy, upload count and saved redraws. Turning off **Apply verified** restores normal uploads and drawing. Model calls, network requests and benchmark readbacks run outside the animation tick. Shader studies use a separate DirectX 12 command queue on the same device. The preview fence no longer includes commands submitted by the study. Both queues still share GPU execution capacity and the same memory budget. If queue creation fails, the study returns without activating a plan or changing the preview queue.

The local model proposes testing Fresh or Stream first. Fresh allocates an upload buffer. Stream rewrites a buffer after its previous draw has completed. The background study changes vertex data for batches of 1 to 64 sprites. It checks 16 GPU buffer copies byte for byte and measures CPU upload time separately. One warmup pair precedes seven timed pairs. Stream must win six pairs and have a median under 95% of the Fresh median to be preferred at startup. The study must complete on the active device before the editor can adapt live uploads or skip identical draws.

On the first Stream rewrite the editor keeps the upload buffer mapped for subsequent writes. This applies only to buffers of at most 64 sprites (6 KiB of vertex data). The CPU writes after the previous draw fence completes. It compares geometry in ordinary CPU memory and never reads the upload mapping. Replacing the buffer releases the mapping. Fresh uploads still map and unmap once. If the first streaming map fails, the renderer retries the same frame with fresh storage. An out-of-memory result activates temporary pressure handling. Other mapping failures disable streaming. A write can finish within one clock tick. In that case the study and the live tuner use the first later timestamp as a conservative upper bound, with at most eight clock reads. A stalled or reversed clock supplies no valid timing.

For characters and stages with at most 64 quads, the editor compares adjacent uploads of the same size. It alternates their order and discards pairs separated by more than 250 ms. A gap of two seconds between uploads discards the entire unfinished comparison while keeping the current choice. It samples one pair per eight uploads initially, then one pair per 32. After seven pairs the same six-win and median rule can switch the strategy in either direction. The first complete window per device, driver and shader version is saved locally as an unverified observation. It contains aggregate upload timings, win counts and the outcome. A later study can tell the local model whether Fresh or Stream won or the measurement was inconclusive. Stored advice cannot activate an optimization.

Character and stage texture changes use a separate upload submission. Adding or removing a texture invalidates the cached draw without presenting a blank frame. A successful upload releases its staging buffer after fence completion. The 890M checks both the system and local memory reserves before uploading, including the staged copy, even when learning is off.

When DirectX reports identical allocation size and alignment for one and 64 sprites, the study starts with one sprite and grows to 64 in the same buffer. After all checks pass, a fresh live buffer can hold up to 64 sprites. Only the current vertices are visible to the draw. Larger scenes, unsupported allocations and disabled live plans keep exact-sized uploads. With GPU learning enabled, a vertex allocation failure also contributes to memory backoff when the editor uses the standard path. It does not disqualify a shader.

The empty editor skips redundant background clears for up to 160 ms after a successful visible presentation. It refreshes after window damage or a content change. **Idle redraws saved** counts only skipped empty frames. Image and animation counters are separate. During a resize, Load project and Recover autosave stay disabled until the worker releases the current image, even if you discard the result.

The viewport can retain an unchanged image for up to 160 ms. Animation and input continue to advance. Changes to vertex bytes, texture order, draw ranges, the window or another presentation force a redraw. Static image sources are invalidated on replacement. Presented FPS counts newly presented frames, so it can fall for a still scene while skipped draws increase. Timing an upload alone cannot establish the frame rate or graphics hardware throughput.

For a verified live sprite batch of at most 64 sprites, the editor can redraw unchanged vertex bytes directly from the completed buffer. A texture change, altered draw ranges, window damage or the 160 ms refresh still triggers a draw with the current bindings. **Redraws without upload** counts these submissions separately from held frames and vertex rewrites. These draws add no upload timing samples. Position or UV changes require a new upload. A rejected submission cannot make its uploaded bytes look like the last successful frame.

The performance graph retains up to 240 newly presented frames. Blue measures elapsed editor work for the tick, including presentation and the queue wait. Green measures the DirectX commands between queue timestamps. Each trace reports its own 95th percentile. A held image, an occluded presentation or a clear while waiting for memory does not create a new sample. **Export CSV** writes `frame,frame_ms,gpu_ms` in chronological order. A blank GPU field means no reliable timestamp was available for that frame. These frame times are separate from the CPU upload comparisons used to select Fresh or Stream.

The preview queues its draw completion signal after the final back-buffer transition and timestamp resolve, before the synchronized swap-chain presentation. The editor still calls Present with a sync interval of one. It waits for that exact draw signal on the original queue before resetting the command allocator, rewriting vertices or reading timestamps. This lets display work continue after the draw is complete. Buffer resize and normal shutdown still drain the presentation queue. A later frame can still wait for an earlier presentation.

The graph also breaks down the slowest frame in the window. **Present** measures wall time in the swap-chain presentation call. **Fence** combines the time to signal before Present and the time spent confirming draw completion afterward. **Other** includes the remaining editor work and any scheduling delays. These three intervals add up to the elapsed time of that same frame. GPU queue time overlaps the intervals and must never be added to them. **Export CSV** also writes `performance-stages.csv` with the same rows and three extra columns for these intervals. Blank stages indicate a missing or inconsistent measurement. Zero is a valid call duration at the clock’s resolution. Monitoring off skips these measurements.

A failed Stream rewrite retries the current frame with a new buffer before submission. The editor records the failure and blocks vertex streaming across launches. Resize shader and resize working-set exclusions are independent. Choose **Retest** to rerun the copy, readback and timing checks. A device loss still requires graphics recovery.

### Recovering a removed device

**Retry renderer** releases the old preview resources, waits for any cancelled AI study to finish and restarts the selected graphics provider. The editor keeps the project open. Device recovery clears the character preview, so reopen that preview after the renderer starts. If the device is still healthy and a failed upload stopped the preview before submission, Retry can restart its timer without rebuilding the device. If a presentation or upload timed out after the queue accepted its fence signal, **Retry renderer** checks the original queue without waiting again. It only resets the preview after that exact fence value completes on a healthy device. Reopen character preview after this recovery. An outstanding submission stays blocked. A failed presentation or missing queue signal still requires device recovery or an application restart.

Recreating the device does not clear its saved failure history. Choose **Retest** in Local AI after recovery. Only fresh tests can restore the previously blocked paths. The Windows software diagnostic deliberately removes a private WARP device and compares a new readback after restart. Hardware and hardware-probe runs skip this removal test.

### Radeon 890M shared memory

With **Apply verified** enabled and a tested GPU plan, the editor recognizes a local AMD adapter with a Radeon 890M name and D3D12 unified memory support. Every second of active preview it checks available system RAM and the DXGI local budget. The two limits overlap. A 32 GiB machine cannot allocate all 32 GiB to DirectX. These limits are conservative defaults pending physical measurements.

The host reserve is one sixteenth of visible RAM, bounded between 512 MiB and 2 GiB. The local reserve is one sixteenth of the DXGI budget, bounded between 128 and 512 MiB. A resize must fit under both limits, including estimates for row-padded upload and readback, the two textures, alignment, 4 MiB of overhead and a CPU result buffer. Automatic mode can fall back to CPU. Explicit GPU requests remain on the GPU or report a failure.

For a repeated resize on the 890M, the editor checks the active device, exact dimensions and completed fence under the same lock used for dispatch. A matching working set already counts against memory usage. The guard reserves 4 MiB of additional overhead and the new CPU output without charging the same textures a second time. A missing session, a changed size or a fresh retry must pass the full allocation check. The editor only retains working sets of up to 64 MiB after measured wins.

For a fresh resize or new image upload, the editor asks DirectX for each texture's allocation size with `GetResourceAllocationInfo`. It uses the larger of that size and the aligned pixel estimate. An invalid allocation size blocks the operation. The offline simulation uses only the aligned estimate. A preview samples its output texture directly, so it needs no readback buffer.

The 890M preview checks the budget even without a learned plan. A driver allocation failure during a texture upload records a transient preview incident when learning is enabled, even if a smaller upload rescues the frame. An admission check alone does not increase the failure count. If the compute path would exceed the budget, the editor can use a verified CPU filter and upload the result when both the CPU buffer and upload fit. It also checks the original image before an unfiltered upload. If no path fits, the editor clears the stale image once and displays **Preview waiting for shared memory**. It retries once after four healthy readings a second apart. Each reading must cover the current image upload or a supported CPU reduction including its temporary pixels. A 4096 × 4096 image needs at least 132 MiB for an original upload, so the general 128 MiB local recovery threshold alone cannot trigger that retry. Another failure stops the timer until **Retry renderer**. Waiting ticks do not count as saved redraws.

When either reserve is breached or memory telemetry is missing, the editor drops idle resize resources, suspends paired timing comparisons and keeps rewriting verified vertex buffers after the fence when the next batch fits. New comparisons begin after four consecutive healthy samples with an extra 512 MiB host and 128 MiB local headroom. Missing a full polling interval resets the count of healthy readings. Temporary allocation or budget failures add 4 to 64 seconds of cooldown. Repeated failures extend this interval. No persistent shader exclusion follows from a temporary shortage. Map failures and pixel mismatches still use the separate persistent health policy.

With automatic learning and GPU tests enabled, the editor stores a count of up to five recent memory failures and the last failure time in a separate, checksummed `.pressure` file keyed by adapter, driver, shader and test version. A new plan inherits only the remaining cooldown. After a second failure during cooldown or within one minute of its end, the local model receives a fixed warning about temporary allocations. The 890M guard keeps an extra 64 MiB of local headroom and 256 MiB of host headroom until one minute past the cooldown. This history expires at most 124 seconds after the last event. The editor ignores invalid, future-dated or stale records. A busy store can prevent saving the history, while the live guard continues to operate.

Before compiling candidate shaders, before timing them and before testing buffer reuse, a Radeon 890M study needs the same headroom as recovery. If memory is low or unavailable, the editor withholds the partial plan and preserves existing exclusions. For an automatic study, it samples memory once a second during active preview and retries once after four consecutive healthy readings. A second deferral or a deferred manual **Retest** needs a new **Retest**. Disconnecting or disabling learning cancels the wait. Resizing with the original shader still checks the shared budget when no verified plan is active.

If an allocation fails during shader compilation, validation, timing, buffer reuse or a vertex study, the editor stops the study and withholds the partial plan. It records one unverified failure note per device identity and increments the short-lived pressure count. The automatic 890M retry waits for the cooldown and four healthy samples. A low admission reading alone does not increment that count. Device removal takes priority and requires explicit recovery.

If a resource cannot be initialized for a reason other than memory exhaustion, the study stops and requests **Retest**. It preserves earlier restrictions and does not blame a shader for a shared setup error. Unavailable timestamp support leaves the pixels usable and the timing unavailable. Running out of memory while creating a timer or reading its results interrupts the study under the same policy as a failed texture allocation.

During a verified live sprite preview, a failed fresh upload can reuse the preceding buffer when its fence has completed and the current geometry fits. The renderer writes the current vertices, excludes the interrupted timing pair and counts a successful recovery under **upload allocation recoveries**. If that buffer is unavailable the editor cannot use this fallback. The Windows diagnostic injects allocation failures without filling memory. It checks all 320 pixels in the recovered frame and confirms that five interrupted shader studies cannot install a plan.

**Performance monitoring** shows the active policy in the Local AI results label. The hardware test logs the available memory and DXGI headroom. The additional 256-frame offscreen test simulates the pressure signal without exhausting the machine. It checks all 81,920 pixels and requires 160 consecutive rewrites and a complete timing window after recovery.


### Public research and privacy

The background worker makes direct, unauthenticated HTTPS GET requests to fixed locations for [OpenCV area resampling](https://raw.githubusercontent.com/opencv/opencv/4.x/modules/imgproc/include/opencv2/imgproc.hpp) and [W3C alpha compositing](https://www.w3.org/TR/compositing-1/). With **GPU tests** enabled, it also checks [Microsoft HLSL groupshared memory](https://raw.githubusercontent.com/MicrosoftDocs/win32/docs/desktop-src/direct3dhlsl/dx-graphics-hlsl-variable-syntax.md). These sites see ordinary connection metadata including the public IP. Requests carry no prompt, project name, asset, model output, cookie or custom query. Redirects are disabled. The limit is 512 KiB per response and 180 characters per topical excerpt. The editor rejects oversized declarations before reading the body and checks the byte count when the server specifies a length. A truncated page gets one retry. Even if the expected phrase arrived, the editor discards the incomplete excerpt and leaves any earlier cache entry unchanged.

The local model receives the excerpts as unverified data. It can suggest the first candidate to try. The editor tests its compiled candidates and records the proposal separately from evidence. It never downloads executable filters, installs dependencies or runs source text. Each successful excerpt is cached for 24 hours. Startup and reconnect reuse fresh excerpts. A changed passage changes the research key. **Retest** requests a fresh copy. The editor retries a temporary connection error or HTTP 408, 500, 502, 503 or 504 once after a short pause. A Retry-After response, a rate limit, invalid content or an oversized response ends that request without an immediate retry. Turning off web research or cancelling the study prevents a pending retry. Public excerpts stay outside the verified reference library.

If a source stays unavailable, the status names it and **Results** gives the reason. Local experiments can still run. An unavailable reference does not count as a GPU fault. To refresh the reference later, select **Retest** with web research enabled. The online Windows diagnostic still requires the Microsoft HLSL attribution for the shader proposal. It reports missing attribution separately from missing model proposals or missing shader measurements.

### Files and recovery

**Open AI folder** opens `%LOCALAPPDATA%\MTBStudioX\WindowsNext\AI`. The folder is shared by projects for the current Windows user. Use it only for knowledge appropriate to share across those projects.

| File | Purpose |
| --- | --- |
| `connection.cfg` | Server address, model ID, startup preference and optional local GGUF path. A missing or invalid profile disables automatic connection. |
| `automatic.cfg` | Opt-in for local studies. Missing or damaged preferences disable automatic learning. |
| `render.cfg` | Separate preferences for Web sources and Apply verified. Both default to off. |
| `dx12-*.health` | Device, driver and shader-specific exclusions. A damaged file pauses tuning until a successful explicit retest. |
| `gpu.cfg` | GPU test preference. Missing or damaged settings disable the test. |
| `opencv.excerpt`, `w3c.excerpt`, `microsoft.excerpt` | Short unverified passages with retrieval timestamps. Can be deleted with the editor closed. |
| `automatic.lock` | Coordinates writers across editor instances. The operating system releases the lock on exit. |
| `knowledge.mtbknowledge` | Optional reference library saved by `EnhancedKnowledgeBase::save_to_file`. |
| `learning.mtblearn` | Optional experiment and failure records saved by `EnhancedEpisodicMemoryStore::save_to_file`. |

Automatic updates refuse to replace a damaged or backup-only learning file or evict existing records. Restore the checked backup to the primary path with all editors closed before resuming writes. Use **Reconnect** to reload evidence or apply edited settings. The panel checks each store independently and reports whether it used a `.bak` copy. A missing or damaged store does not block the other store. Backup recovery leaves the files on disk unchanged. The panel does not persist chat history or promote model answers to verified evidence.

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

When a GPU study finds a new device or shader fault, it writes the exclusion to the separate health file before saving observations. If the learning store is full or its backup cannot be replaced, existing and newly recorded exclusions stay in force. An explicit **Retest** can clear a restriction only after its results are saved.

The reference library uses the MTBKNOWLEDGE header. The experiment store uses MTBLEARN. The default file limit is 32 MiB. Saves stage a replacement and validate the previous file before rotating it to `.bak`. If the primary fails validation, the loader tries the backup. The checksum detects accidental corruption. Source trust requires independent evidence.

The default experiment capacity is 4,096 records. Verified failures are protected from eviction. A stronger observation can update an existing record with the same content identity. A failed batch commit leaves the previous in-memory records available. Use a single writer per file across processes.

## Verify from the repository root

```sh
cmake -S WindowsNext/Tests/intelligence/ai_knowledge_learning_standalone -B build/ai-learning
cmake --build build/ai-learning --config Release
ctest --test-dir build/ai-learning -C Release --output-on-failure
```

The standalone suite uses separate writer and reader processes for all five studios and Shared. It covers damaged primaries, backup recovery, model request construction, policy gating, benchmark comparisons and concurrent reads and writes. Its Windows panel test uses an injected transport by default. It creates and destroys isolated GUI instances in a temporary directory, leaving the editor profile alone.

### Native Windows test of the full editor

The [Native Windows local model workflow](../../.github/workflows/windows-local-model.yml) builds the editor and the optional `ai_managed_gui_live_test` target on fresh Windows Server 2022 and 2025 runners. The workflow verifies the server and GGUF SHA-256 digests before using either file. The editor launches the server itself.

Run the driver only in a disposable Windows user account. It refuses to overwrite an existing WindowsNext profile and leaves its synthetic test profile in the disposable account for inspection. With `LocalAI` installed beside the built editor, use these commands from the repository root.

```powershell
cmake -S WindowsNext -B build -A x64 -DBUILD_TESTING=OFF
cmake --build build --config Release --parallel --target mtbstudiox_pro ai_managed_gui_live_test ai_dx12_render_test
.\build\Release\ai_dx12_render_test.exe --probe
.\build\Release\ai_dx12_render_test.exe .\build\Release\resize_rgba.cso --hardware
.\build\Release\ai_managed_gui_live_test.exe ".\build\Release\MTBStudioX Pro.exe" ".\Qwen test.gguf" "new-captures" --online --hardware
```

The hardware run requires a DX12 graphics adapter and the bundled Qwen test model. The default script also needs access to the public documentation sources. In the packaged Qwen edition run `.\Test-PhysicalGpu.ps1` from a clean interactive Windows account to perform both tests and collect logs, adapter details, PNGs and learning records in Documents. The model runs on CPU through llama.cpp. The GPU executes the rendering kernels. A software adapter fails the hardware diagnostic.

For the 32 GiB Radeon 890M target, run `.\Test-PhysicalGpu.ps1 -RequireRadeon890M -Require32GiB`. The script selects the requested adapter in the diagnostic and editor child processes, checks AMD identity, unified memory, installed module capacity and live budget reporting, then restores the prior environment. Windows can expose less memory than the installed capacity. If firmware does not expose the RAM module capacity, omit `-Require32GiB` to check rendering alone. The script saves CPU, visible and installed RAM, driver and test details locally. A software adapter cannot pass.

To check a Radeon 890M without public documentation requests, run the following command in the extracted Qwen package on a fresh Windows test account.

```powershell
.\Test-PhysicalGpu.ps1 -RequireRadeon890M -Require32GiB -Offline
```

The offline driver still sends local requests over loopback to the bundled CPU server. It checks both tile layouts, local evidence, live frame exports, simulated GPU failure recovery and rollback. It rejects unexpected documentation excerpts and web references in the saved records. Use a separate clean test account for each run. The hardware script always requires a physical adapter.

For software checks omit `--hardware` from the render test and replace it with `--warp` on the GUI driver. To exercise only local CPU learning in the GUI, omit both `--online` and `--hardware`. Online DirectX GUI runs require three attributed excerpts. Use `--offline` in place of `--online` for the same local checks without web research.

The separate offline software job provisions its pinned model and server first. After provisioning it runs the GUI driver with `--offline --warp --interrupt-server`. The test checks the child process, parent, live handle and bundled executable path before interrupting its own server during a request. It requires an offline status, a real reply after explicit reconnect and two distinct unverified failure observations on disk. The interrupt option is rejected in hardware mode.

The driver checks that the server belongs to the editor, verifies two different references across a full process restart and asks about a saved failure. It enables learning, checks the durable experiment records and requires the model to name both measured improvements after restart. It adds a relevant reference, checks the new proposal and confirms that a second reconnect reuses the result. A fallback reply fails the model checks. Further checks cover normal exit, disconnect, cancellation, missing models and occupied ports. The third argument enables real GUI image import, resize, PNG export, restart and rollback checks and names a new directory for screenshots, images and the synthetic learning file. The separate Direct3D 12 test reads back offscreen preview pixels and compares larger fixtures with CPU references. Inference uses the actual Windows executable and WinHTTP.

### Opt-in Windows test with a running model

Keep the example server running. From the repository root after building the standalone tests in Visual Studio, run

```powershell
.\build\ai-learning\Release\ai_panel_test.exe --live http://127.0.0.1:18080 mtb-qwen
```

This test uses the actual panel, model discovery and WinHTTP transport. It asks the same question twice with different saved evidence, checks for `LANTERN-742` then `COBALT-915`, requires the model and evidence ID in the source list, and verifies that disconnect survives reopening. A model that ignores the evidence fails the test. To verify full application startup separately, close WindowsNext after connecting with **Connect on startup** checked, relaunch it, and check **Local AI** for the ready status and store counts before asking a question.

The desktop studies use built-in CPU algorithms and approved DirectX 12 shader templates. Approval of outside research, general-purpose benchmarks and deployment of implementation changes remain separate operations.

### Adaptive preview timing on Radeon 890M

With **Auto-learn**, **GPU tests**, **Apply** and local startup enabled,
restart the editor with Automatic or GPU compute. At swap-chain creation
the editor checks for a physical, local AMD Radeon 890M with UMA, a healthy
device record, free system memory and local DXGI budget. Windows reports
shared memory through overlapping counters. The editor checks each budget
independently. It never assumes that 32 GiB is dedicated video memory.

The waitable swap chain allows one outstanding frame. While DXGI is busy
the editor continues processing messages. Repeated preview requests share
one pending tick. A signal permits a presentation. Resource reuse still
requires the DirectX draw fence. A busy signal that remains unavailable for
100 ms falls back to ordinary synchronized presentation.

Once a verified local GPU plan is active, continuous animation measures
60 intervals between admitted updates, including held images. Six or more
gaps over 25 ms start a 60-interval trial of a high-resolution one-shot
timer at 60 Hz. The timer must reduce the count of those gaps and cut the
sum of time above 16.667 ms by at least 20 percent.
Two consecutive windows losing that advantage revert to the window timer.
A rejected trial or regression waits 30 seconds before a new comparison.
A pause, minimize, speed change, memory shortage or interruption over 250 ms
discards the timing comparison. Missed slots advance without catch-up draws.
A successful clock choice is measured again on each session. A failed timer
or flip signal suppresses automatic probing for 24 hours on that adapter and
driver if its .clock record can be saved. A malformed record blocks probing.
Shader exclusions and memory-pressure history remain independent.

Export CSV writes performance-cadence.csv alongside the frame and stage
files. The last 240 submitted frames are retained. Sequence counts submissions
since the monitor reset. Interval measures elapsed time between completions,
including intentional holds. Ready is the wait for the submitted update.
The optional last-present, displayed-present and refresh counters come from
DXGI. None of these columns measures the time photons reach a screen.

For a hardware-only check, use a clean interactive Windows account and
the unpacked package. The following test requests the adaptive swap chain
before the driver enables and verifies local AI in the fresh profile.

```powershell
.\Test-PhysicalGpu.ps1 -RequireRadeon890M -Require32GiB -Offline -Playback adaptive
```

The script records real CPU Qwen responses, driver details, a ten-second
4x playback run and playback.csv. Review the Playback timing line in
inference.txt for trials, wins and stops. A healthy baseline may need zero
trials. For a forced control, select standard, waitable or scheduled in a
separate test account. The same three values of MTB_DX12_FRAME_PACING
override automatic selection for diagnostics. Clear the environment variable
to resume normal startup. The dedicated WARP verification process can
simulate timing decisions using adaptive. It cannot enable Radeon hardware
policy or write a Radeon clock result.

To review a saved sample, run Measure-Playback.ps1 with -Capture pointing to
the captures directory and -Playback matching the test. Completion gaps and
work plus admission cover the retained rows. Query time measures a synchronous
read of the frame label. Observed changes can miss intermediate frames.
