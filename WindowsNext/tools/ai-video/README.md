# tools/ai-video
Free AI asset tools for the fighting game. See `docs/fighting/AI_TOOLS.md`.
- `video_to_sprites.py` – clip → sprite sheet (MTB fight sheet 2), chroma key, feet anchored, drift check.
- `wan_animate_jobs.py`, `moves.json` – one Wan2.2-Animate job per move (commands from the Wan README; not run here – no GPU).
- `amd/` – AMD (ROCm) kit: install scripts, flash_attn stand-in, runner, self-check, `small/` 4-bit profiles. UNVERIFIED on AMD.
- `3d/` – TripoSR mesh + JAX colour projection and rig scripts used for Brannoch (set TRIPOSR_REPO / MTB_RIG).
No model weights, generated meshes or owner art are stored here.
