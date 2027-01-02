# MTB AMD video kit (Ryzen AI 9 HX 470 · Radeon 890M · gfx1150 · 32 GB shared)

**Status: UNVERIFIED on AMD hardware.** The cloud workspace has no GPU. What was tested here (CPU):
the flash_attn stand-in vs an independent reference (8/8 PASS, error ≤ 7e-16 in float64),
the runner (hides xformers, refuses with no GPU), and the self-check (refuses with no GPU; `--cpu-ok` passes).
Nothing here installs itself. You run it.

## How it works
The models are not rewritten. Their CUDA-only parts are swapped out at run time:
| CUDA-only part | AMD replacement |
|---|---|
| `flash_attn` | `shims/flash_attn` on PyTorch SDPA (ROCm uses AOTriton for it) |
| `xformers` | hidden by `run_repo.py`, so the repo uses plain PyTorch attention |
| `bitsandbytes` 8/4-bit | do not use the `--load_in_8bit/4bit` style flags; use fp8/fp16 checkpoints |
| `device="cuda"` | already works: ROCm PyTorch shows the AMD GPU as `cuda` |
| NVIDIA torch from `requirements.txt` | blocked by `torch-pin.txt` constraint |

## Steps
1. Windows: `install_windows.ps1` (PowerShell). Linux: `install_linux.sh`.
2. `python mtb_amd_check.py` must print `READY`.
3. Models in **ComfyUI** (start with `--use-pytorch-cross-attention`): load the built-in template.
   Models from their **own repo**: `python run_repo.py <repo> <script> <args>`.

## The tools on this machine (32 GB shared memory is the limit)
AMD's own Wan 2.2 14B test needed ~42 GB peak GPU memory on a 128 GB Strix Halo, so 14B models are **not expected to fit** here.
| Tool | Route | Expect on HX 470 / 32 GB |
|---|---|---|
| Wan 2.2 TI2V-5B | ComfyUI template, or `run_repo.py Wan2.2 generate.py --task ti2v-5B --offload_model True --convert_model_dtype --t5_cpu` | Best first try |
| Wan 2.2 Animate-14B / Wan 3.0 14B | — | Too big; rent/free online GPU |
| LTX-2.5 | ComfyUI (distilled / fp8 checkpoint) | Try smallest variant |
| HunyuanVideo 1.5 | ComfyUI, fp8 + offload | Borderline (not for EU/UK/KR users) |
| Mochi 1 | ComfyUI, fp8 + offload | Borderline, slow |
| FramePack | its repo via `run_repo.py` (flash_attn/xformers/sage are optional there) | Publisher lists NVIDIA only; untested on AMD |
| CogVideoX 2B | diffusers / ComfyUI | Should fit |
| Open-Sora 2.0 (11B) | its repo via `run_repo.py` | Too big without heavy offload |
| Kandinsky 6.0 Video Lite | its repo via `run_repo.py` | Should fit |
| Allegro | diffusers | Should fit, slow |
| Stable Audio Open 1.0 / 3.0 | ComfyUI audio template | Should fit |

Expect minutes per short clip, not seconds: AMD's 8060S (a bigger iGPU) took ~27 min for one 81-frame 640×640 Wan 2.2 14B clip.

## Rollback
Delete the `mtb-amd` folder. Nothing outside it is changed (except the driver/Python you install yourself).

## Small versions (folder `small/`)
Small, 4-bit (GGUF) versions of Wan 2.2 sized for this machine, one profile per build item:
`sprite-small` (moves, 704×704), `sprite-tiny` (quick tests, 480×480), `cutscene-small` (1280×704, ≤5 s),
`cutscene-14b-small` (14B quality, experts loaded one at a time, 832×480), `arena-loop-small` (moving arena layers, ≤3 s).
- `python small/make_small.py list` — profiles and weight sizes vs the 24 GiB budget.
- `python small/make_small.py moves ../moves.json Brannoch --out plan.json` — per-move size, frames (4n+1), prompt, and the `video_to_sprites.py` command.
- `python small/make_small.py clip cutscene-small 4 "castle gate opens"` — one clip.
Needs the ComfyUI-GGUF custom node. File sizes are from the model pages; memory while generating is not measured.
Tests: `python small/test_make_small.py` (8/8 PASS here).
