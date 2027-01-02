# Free AI and game tools for the MTB build

Free only; nothing here needs a paid plan. Nothing is installed by the editor. **None of it has been run on
the owner's AMD machine yet** (Ryzen AI 9 HX 470, Radeon 890M, 32 GB shared) unless a line says so.
Licences change; check each page before commercial use.

## How each kind of tool reaches the engine
| Output | Engine slot | Tool in this repo |
|---|---|---|
| Fighter move clip (magenta background) | sprite sheet "MTB fight sheet 2" | `tools/ai-video/video_to_sprites.py` (foot-anchored, drift check) |
| Move job list | one clip per move | `tools/ai-video/wan_animate_jobs.py`, `amd/small/make_small.py` |
| Arena layer image / loop | Stage Studio layer (64 slots) | Stage Studio "Add layer"; 8192×4096 limit, 768 MiB budget |
| 3D fighter mesh + rig | Character Studio / GLB | `tools/ai-video/3d/` (TripoSR + JAX colour and rig) |
| Cutscene / intro | movie export, cutscene hook | planned (not built) |
| Sound / music | sound slots | planned (not built) |

## 1. Video generators (make new clips)
Wan 2.2 (5B and 14B, Animate), Wan 3.0, LTX-2.5, HunyuanVideo 1.5, Mochi 1, FramePack, CogVideoX 2B,
Open-Sora 2.0, Kandinsky 6.0 Video Lite, Allegro. Audio: Stable Audio Open 1.0, Stable Audio 3.0.
AMD route and memory fit: `tools/ai-video/amd/README.md`; small 4-bit profiles: `amd/small/`.

## 2. AI video editors (fix and finish clips)
| Tool | What it does for the build | AMD note |
|---|---|---|
| Video2X | upscale (Real-ESRGAN, Real-CUGAN, Anime4K) + RIFE frame interpolation, GUI and CLI | Vulkan – no ROCm needed |
| Real-ESRGAN (ncnn-vulkan) / Upscayl | upscale sprite frames and arena art toward 4K | Vulkan |
| RIFE (ncnn-vulkan) | in-between frames: smoother moves, 60 → 120 fps clips | Vulkan |
| Flowframes | frame interpolation GUI (Windows) | any GPU |
| REAL Video Enhancer | RIFE + ESRGAN in one GUI (Windows/Linux/macOS) | check backend |
| rembg / BiRefNet | cut fighters out when the background is not a flat key colour | PyTorch/ONNX (CPU works) |
| Whisper | subtitles and timing for cutscene voice | PyTorch (ROCm or CPU) |
| Shotcut, Blender VSE | cut and assemble cutscenes | CPU/OpenGL |

Rule for sprites: interpolate or upscale **before** `video_to_sprites.py`, so the foot-drift and key checks
run on the final frames.

## 3. Game editors (hand work on top of AI output)
| Tool | Use | Licence |
|---|---|---|
| Blender | 3D fighters, retopology, rigging, rendering sprites from 3D | GPL |
| Krita | painting arena layers, fixing frames | GPL |
| LibreSprite / Pixelorama | frame-by-frame sprite clean-up (Aseprite is paid, so not listed as the default) | GPL / MIT |
| GIMP, Inkscape | image and vector work | GPL |
| Tiled, LDtk | tile/level layouts for non-fighting modes | free |
| Audacity | cut and level sound effects | GPL |
| Pencil2D, Synfig | hand-drawn 2D cutscenes | GPL |
| Papagayo | lip-sync for voiced cutscenes | GPL |

## Rules
Use only the owner's own or properly licensed art. No model weights, private records or credentials go in the repo.
Combat timing, specials, finishers, Conquest, bosses, hazards and modes belong to ChatGPT's rules; tools here only
make presentation assets.
