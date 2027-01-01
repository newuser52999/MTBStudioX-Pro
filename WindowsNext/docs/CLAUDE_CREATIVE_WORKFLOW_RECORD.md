# Claude creative-workflow record (resumable)

Owner work order of 1 Jan 2027, Part B. This file records what was proved, where and how, so any session can resume from it. Labels: **implemented**, **tested** (by the builder), **independently verified**, **failed**, **blocked**, **proposed**. Nothing here was measured on Windows, MSVC, the Radeon 890M, DX12, Vulkan, HIP, XDNA 2, temperature, power or sustained real gameplay. Those stay unverified.

## Session 1 — 1 Jan 2027 (cloud VM)

**Environment:**
- Ubuntu 24.04.5, Intel Xeon 2 vCPU, GCC 13.3 (editor build), Qt 6.4.2.
- FFmpeg 6.1.1 with libx264, Xvfb.
- Mesa 25.2.8 llvmpipe: software OpenGL 4.5, no GPU.

**Source:**
- `main` @ `32f10fa`.
- `claude-physics-development` @ `28b83e2` is 312 commits behind `main` and was left unchanged.
- Desktop edits go on focused `claude/*` branches.

### Reproduce

```bash
cmake -S WindowsNext -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMTB_BUILD_QT_EDITOR=ON -DBUILD_TESTING=OFF
cmake --build build --target mtbstudiox_editor -j2            # 2 min 13 s here
QT_QPA_PLATFORM=offscreen "build/Source/Editor/MTBStudioX Editor" --self-test /tmp/wf/editor-check
Xvfb :99 -screen 0 1920x1080x24 &
DISPLAY=:99 QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 "build/Source/Editor/MTBStudioX Editor" --cinema-test /tmp/wf/cinema-check
DISPLAY=:99 QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 "build/Source/Editor/MTBStudioX Editor" --cinema-test-1080p /tmp/wf/cinema-1080
# independent decode of every produced film
ffprobe -v error -count_frames -select_streams v:0 -show_entries stream=codec_name,width,height,r_frame_rate,nb_read_frames:format=duration -of csv=p=0 <file.mp4>
```

### Results

| Check | Result | Independent evidence |
|---|---|---|
| Linux Qt editor build | **tested**: builds | — |
| `--self-test` | **tested**: 47/47 PASS, about 5 s | log lines quoted below |
| `--cinema-test` (character → render → GLB → MP4 → timeline → undo/redo → rollback of a failed import → save → reopen → package export) | **tested**: RESULT PASS, about 10 s, llvmpipe, libx264 | ffprobe: H.264, 640×360, 24 fps, 24 frames, 1.000 s. GLB: glTF 2, 1 mesh, 1 skin, 1 animation, 53 nodes, 1 material, no images (colour baked into vertices) |
| `--cinema-test-1080p` (9 s, three cuts) | **tested**: RESULT PASS, 188 s of CPU rendering | ffprobe: H.264, 1920×1080, 24 fps, **216 frames, 9.000 s** for each of the 3 films |
| Stage Generate → Play → save → reopen → Play | **failed on `main` / #343 head** (no start point after generation); **fixed and tested** on `claude/stage-generated-checkpoints`, draft PR #344 (self-test 47/47) | independent review pending |

Self-test lines used as evidence (main @ 32f10fa):
- `Character: live face drag, undo/redo, expression, hair, wardrobe, colour, project reopen and 95644 GLB triangles passed`
- `Stage: play test (MTBX bridge) ok - landed yes, ran 270 px, jump yes, re-landed yes, restart ok, falls 0`
- `Motion: keys ok ... bone keys ok, upper_arm_l Z at 0.5 s = 45.0°`
- `Movie: subtitle ok, split ok, 2 clips; audio clip ok ... offline mix peak 0.366` (no audio device on the VM)
- `Voice: line ok, 0 local voices, speech skipped (no local voice)`
- `Build: pipeline ... 8 files in ZIP, runtime skipped (development build) ... missing file stops build yes`
- `Racing projects are not available yet: Planned: no racing engine in Core yet.`

### First milestone (one original character and scene, one project)

| Step | Status | Notes |
|---|---|---|
| Original character | **tested** (procedural) | Character Studio seed and controls. Procedural generation from ten authored examples per group, not neural. The optional human head is adapted from MakeHuman; see THIRD_PARTY_NOTICES. |
| Image of the character | **tested** (rendered) | `cinema.png` and `timeline.png` are renders, not neural images. |
| Editable textured 3D character | **partly**: editable and skinned GLB tested; **textures no** | Vertex colours only, no texture images. |
| Animate it | **tested** (procedural rig) | 52-joint locomotion rig in Cinema; Motion Studio keys. |
| Use it in a playable level | **gap** | The Stage play test uses the built-in explorer (two baked looks), not the designed character. Linking the Character Studio character into the stage player is **proposed**. |
| Run a simulation | **partly** | MTBX physics bridge stepping in the Stage play test. No separate Simulation-studio scenario was run. |
| Export a short movie from the same project | **tested** | Cinema take to MP4 on the timeline, package export. |
| Change the outfit once; linked uses update; prior versions recoverable | **not implemented** | Takes are baked snapshots (GLB/MP4 under `Assets/Cinema/Take-…`). Older takes stay recoverable, but nothing live-updates. Needs the shared asset identity and revision below. |
| Reopen from a clean workspace | **tested** | Save, reopen and package reload in Core, both inside the test. |

### The 15 areas

| # | Area | State on main (evidence) | Label |
|---|---|---|---|
| 01 | Image creation | No text-to-image, inpainting or outpainting provider in the editor. Renders only. | **blocked**: needs a compatible local model; no downloads allowed |
| 02 | Video creation | Cinema renders procedural films; MP4s verified by decode. No neural text-to-video or image-to-video. The CUDA-dependent Wan preset was not audited this session. | cinematic path **tested**; AI video **blocked** (model and GPU) |
| 03 | Character generator | Body, face, hair, outfit and mood controls; seeded regeneration; undo; reopen. | **tested** (self-test). Front, side and back view consistency: **proposed** |
| 04 | Game creation | Prompt → character + stage; play test; start points; objects; build ZIP. Racing not available in Core. | platformer path **tested**; spawn fix **tested** (#344); other five profiles **not exercised**; standalone runtime skipped in the development build |
| 05 | 3D assets | GLB import and render tested, damaged file refused. No image-to-mesh. | import **tested**; generation **blocked** (model) |
| 06 | Animation | 19-bone rig pose test, 52-joint locomotion, two-bone foot contact. Foot-slip measurement not run. | **partly tested**; metrics **proposed** |
| 07 | Graphics | OpenGL (software here); DX12 view falls back to QPainter on Linux. | **blocked**: hardware |
| 08 | World generation | Seeded stage generation; seams fixed in #343 (Codex). | stage **tested**; terrain, cities and vegetation **not present** |
| 09 | Game AI | Not exercised this session. Checkpoint 45 NPC steering belongs to ChatGPT. | **not started** |
| 10 | Movie Studio | Multi-shot cinema, cuts at 3 s and 5 s, 216 frames decoded; split and subtitles. Fractional frame rates not tested. | **tested** (24 fps) |
| 11 | Image enhancement | None found in the editor. | **proposed** |
| 12 | Audio | Offline mix and clip playback tested; no audio device on the VM; no local voices installed. | **partly tested**; voices **blocked** |
| 13 | Performance | Kernel 1.1 frame and throughput measurements (MTBStudioX-Pro-3a PR #1). Editor startup: window shown 92 ms after creation. | **tested** (synthetic, cloud) |
| 14 | Automatic repairs | Self-test covers backup restore, corrupt-project recovery, refused damaged imports and missing build inputs. | **tested** (existing coverage); failure injection beyond that **proposed** |
| 15 | Quality testing | `--self-test` and the cinema tests automate the creator workflow. Six profiles × five studios not covered. | **partly**; human creative review **pending** |

### Decisions needed from the owner

1. Which branch should desktop work target? `claude-physics-development` is 312 commits behind `main`. Should I update it by merging `main` into it, or keep using focused `claude/*` branches from `main` or from Codex heads?
2. Is any image, video or mesh model approved for local use? Without one, areas 01, 02 and 05 stay blocked.

### Next actions

- Link the Character Studio character into the Stage play test player, reusing the asset identity and revision fields.
- Outfit revision with linked-use update and recoverable prior versions.
- Exercise the other game profiles.
- Fractional frame rates in Movie Studio.
