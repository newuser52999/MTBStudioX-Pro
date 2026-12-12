# Unique3D — optional image-to-mesh provider
Upstream: https://github.com/AiuniAI/Unique3D
Reviewed: 2026-12-12. Repository license: MIT (Copyright 2024 AiuniAI); checkpoint and upstream dependency licenses must be verified independently.

Official single-image to 3D high-fidelity mesh reconstruction. README documents local Gradio `python app/gradio_local.py --port 7860`, supported Windows setup via Python 3.11, Triton wheel and CUDA 12.1, plus Linux Ubuntu 22.04 CUDA 12.1. Gradio is a UI, **not a guaranteed stable REST API**. Image should be well-centered and front-facing for quality, with limited occlusion. Full local inference/mesh output and AMD Windows capability are not verified.

MTB mapping: optional `Unique3D` ImageToMesh provider for Character and Stage Generators; default disabled and license Unknown until checkpoint review. Worker should use an independently tested, version-pinned local entrypoint, no arbitrary Gradio endpoints; import generated mesh through GLB/OBJ validation, preview/undo, and AssetDatabase. Do not auto-install Python packages or download weights.
