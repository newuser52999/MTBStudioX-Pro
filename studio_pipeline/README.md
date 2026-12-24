# MTBStudioX agent and shot pipeline

Choose an **Agent** in Local AI and press **Replay agent** to run a bundled model offline. Choose **Train agent** after setup to retrain only that mode. Each run is stored separately. These are short headless simulations. Agents do not control the active project. **Make movie** currently accepts Jump only.

| Agent | Task | Controls | Success criterion |
| --- | --- | --- | --- |
| Jump | Hurdle course | Wait or jump | Clear five hurdles and land |
| Combat | One-on-one duel | Approach, guard, strike | Land four blows before losing all health |
| Racing | 120 m winding course | Steering, throttle and brake | Pass six gates in order within 11.5 s while respecting road and speed limits |
| NPC movement | Two offset barriers and a destination | Two-axis movement | Pass both openings without collision and reach the goal in 8.5 s |

Combat uses engine hitboxes and guard damage. Its opponent has variable attack timing and knockback. Racing uses a kinematic bicycle model on generated sinusoidal roads. NPC movement uses Modern character controls and the visible next waypoint. It follows a route supplied by the scene. General route planning, full vehicle dynamics and multiplayer strategy are outside these drills.

The three new tasks use separate PyTorch 8-24-3 networks at 10 decisions per second. Each uses 192 scripted demonstrations followed by two rounds of 64 student runs with expert corrections. The trainer picks a checkpoint on 32 validation seeds. It exports an ONNX model and the same parameters for C++ inference. A separate set of 128 seeds plus a demo checks native and ONNX success and finish times. For activation at least 115 tests must pass, the demo must finish, and the outcomes must agree. The bundled C++ tests also cover a different set of 128 seeds per task.

Files in the new training folders include examples.npz, results.json and evaluation.json. Evaluation rows contain seed, ONNX decision count and editor decision count. A failure is -1. In trace.csv the three combat scores represent approach, guard and strike. Racing uses steering and pedal in the first two columns. NPC movement uses horizontal and forward input. The last channel is unused for both. One decision spans up to 12 physics ticks at 120 Hz. The three active files in AI/Training are active-combat.mtb, active-racing.mtb and active-npc.mtb. Move one aside to restore its bundled policy. Install only a matching, validated .mtb file.

## Jump and movie workflow

Select **Jump** for the original obstacle task. The editor runs the 120 Hz physics simulation and writes a trajectory and obstacle layout. **Run folder** opens the latest output. This is a headless replay. It does not take control of your open project.

For **Train agent**, extract the full package to a writable folder and run `studio_pipeline\Setup-Agent.cmd` once with 64-bit Python 3.12 installed. Setup downloads pinned Python packages. A source checkout without the bundled DLL also needs CMake and Visual Studio C++ tools. The editor starts a Python worker using the native movement DLL. It keeps the previous active model on failure. The worker tests ONNX against the editor's C++ evaluator on 128 unseen courses and the demo, then atomically installs `AI\Training\active.mtb` when the checks pass. Move that file out of Training to return to the bundled model. To restore a previous successful run, copy its jump.mtb to active.mtb while the editor is closed.

For **Make movie**, also put Blender, FFmpeg and ffprobe on PATH before opening the editor. This runs the current policy on the demonstration seed and creates a silent film, scene and paired frames. Check job.log for any setup or rendering errors. Jobs work independently of the chat server. If the package contains build_memory.py, it records the jobs locally.

## Inspect the run

Open `courier.mp4` in the example folder or the separate shot archive. The example folder includes the learned `jump.onnx`, generated training pairs, policy results, shot inputs and a C++ trajectory. The 3D scene in `shot.blend` is editable in Blender 4.3. The camera follows an original mechanical courier. The demo is silent. No hardware display setting is changed.

## Reproduce from the package root

The tested build used Python 3.12, a C++17 toolchain, CMake, the CPU [ONNX Runtime 1.23.2 SDK](https://github.com/microsoft/onnxruntime/releases/tag/v1.23.2), Blender 4.3.2, FFmpeg with libx264 and ffprobe. Use the SDK matching your system and architecture. The extracted SDK folder contains include and lib. The Python wheel alone lacks C++ headers. On Windows use a Visual Studio 2022 x64 Developer PowerShell. Put Blender, FFmpeg and ffprobe on PATH. Use a new output directory for each experiment to preserve the previous run.

```powershell
py -3.12 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r studio_pipeline\requirements.txt
.\.venv\Scripts\python.exe studio_pipeline\pipeline.py all --ort-root "C:\SDK\onnxruntime-win-x64-1.23.2" --out build\run01
```

On Linux install the CPU PyTorch wheel first to avoid installing GPU libraries. Set ORT_ROOT to the extracted Linux SDK directory.

```bash
python3.12 -m venv .venv
.venv/bin/python -m pip install torch==2.8.0 --index-url https://download.pytorch.org/whl/cpu
.venv/bin/python -m pip install -r studio_pipeline/requirements.txt
.venv/bin/python studio_pipeline/pipeline.py all --ort-root "$ORT_ROOT" --out build/run01
```

Use `train` for the game path alone. Use `film` on a folder containing episode.json and trace.csv to render an existing replay. Use `finish` to validate paired frames and encode. The script runs local stages through the build recorder when available. Running a build on its own does not retrain the policy. The pinned PyTorch exporter warns about a future API change. Recheck the exported logits and C++ replay before migrating.

## Game path

The Python driver calls a small C ABI in the same process. Each environment owns an independent C++ state. It advances at exactly 1/120 second per tick, without drawing or waiting on the wall clock. Input decisions are sampled only on grounded ticks divisible by six. The runner moves forward automatically. The learned action is wait or jump. Do not interpret the score as a general game-playing result.

The float32 input named `state` has shape [batch,6]. Components in order are distance to the next barrier from the leading edge divided by 10, horizontal velocity divided by 8, height divided by 3, upward velocity divided by 12, obstacle height divided by 2 and obstacle width. Position units are meters. The output is one `jump_logit` per row. A nonnegative logit requests a jump. The actor has a 24-unit tanh hidden layer.

The scripted teacher schedules the jump apex near the obstacle center. No human or commercial game recordings are used. The training run collects 256 demonstrations, then uses six rounds of 24 on-policy episodes with clipped PPO. Rewards are +1 for a clearance, +2 on finishing, a tick cost of 0.001 and a jump cost of 0.01. A collision or timeout returns -1. The critic estimates returns at decision times. A separate set of 48 courses selects the policy. Report accuracies on 128 disjoint test seeds. Both policies passed validation, so this experiment establishes no extra accuracy from PPO.

For a new task, change the simulator, observation schema, scripted demonstration policy, validation and replay together. Compare with a no-action policy. Split courses before generating examples and keep real QA defects separate from training rewards. Human playtest collection, motion matching, generalized NPC strategy and driving require additional data and evaluation.

## Film path

Every fifth 120 Hz sample supplies one frame at 24 fps. Blender constructs articulated legs, a moving camera and the barrier course from the trace. The camera manifest lists frame number, simulation tick, time, camera, look target and actor position. One numbered PNG per frame contains RGB. A second 16-bit grayscale PNG provides a fixed depth conditioning range from 14 to 50 Blender units, near white and far black, clipped outside this interval. Use the paired paths in frames.jsonl to import RGB and control maps in order. Crop or resize both identically.

These are deterministic 3D renders and conditioning data. No video diffusion checkpoint, ControlNet, LoRA, face or voice model was trained. One short continuous shot is a poor independent dataset for training a general video model. Before adapting a model, collect authorized footage across distinct shots and split by shot, with separate evaluation footage. Check for drifting silhouettes, changing costumes and flicker at occlusions. Never infer hardware performance from training throughput.
