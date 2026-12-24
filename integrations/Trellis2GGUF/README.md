# Trellis2-GGUF for MTBStudioX Pro

The Qt editor converts a single masked PNG into an untextured, static Y-up GLB using the 512 geometry pipeline. Preview it before importing into Character Studio. This provider is optional and independent of Hunyuan. No ComfyUI server, remote generation API, background removal, rigging or texture model is used.

## Local setup

1. Review the [Aero-Ex model card](https://huggingface.co/Aero-Ex/Trellis2-GGUF), [TRELLIS.2 MIT license](https://huggingface.co/microsoft/TRELLIS.2-4B/blob/main/LICENSE), [DINOv3 terms](https://huggingface.co/facebook/dinov3-vitl16-pretrain-lvd1689m/blob/main/LICENSE.md) and relevant runtime licenses. Only enable the provider for eligible use. The editor ships no weights or third-party runtime.
2. Use a trusted local [ComfyUI](https://github.com/Comfy-Org/ComfyUI) installation with Python 3.11+, CUDA PyTorch, xformers, Pillow, NumPy, trimesh 4+ and the [Aero-Ex extension](https://github.com/Aero-Ex/ComfyUI-Trellis2-GGUF/tree/b3b9e951874c5fb5c936566c93b908299be08b2c). Follow its native dependency instructions for your CUDA, Torch and Python versions, including CuMesh, o_voxel, nvdiffrast, flex_gemm and Triton. Use the directory name below. The adapter imports the extension's pipeline directly and expects the default ComfyUI models directory. Use a dedicated installation if your files differ.

   Example PowerShell commands from this repository's integrations/Trellis2GGUF folder, with your own paths. Skip cloning if the extension is already installed.

   ```powershell
   $env:MTB_TRELLIS_COMFYUI = 'C:\AI\ComfyUI'
   $env:MTB_TRELLIS_PYTHON = 'C:\AI\venv\Scripts\python.exe'
   $ext = Join-Path $env:MTB_TRELLIS_COMFYUI 'custom_nodes\ComfyUI-Trellis2-GGUF'
   git clone https://github.com/Aero-Ex/ComfyUI-Trellis2-GGUF $ext
   git -C $ext checkout b3b9e951874c5fb5c936566c93b908299be08b2c
   ```

3. After installing the dependencies, confirm CUDA and fetch only the selected profile. The setup utility needs huggingface_hub for downloads. Omit `--download` to verify an existing installation offline.

   ```powershell
   & $env:MTB_TRELLIS_PYTHON -I -c "import torch, xformers, gguf, trimesh; assert torch.cuda.is_available()"
   if ($LASTEXITCODE -ne 0) { throw "Check CUDA and Python dependencies before downloading." }
   & $env:MTB_TRELLIS_PYTHON .\setup_models.py $env:MTB_TRELLIS_COMFYUI --quant Q4_K_M --download
   if ($LASTEXITCODE -ne 0) { throw "Model setup failed." }
   & $env:MTB_TRELLIS_PYTHON -I -X utf8 .\worker.py --check-runtime --model $env:MTB_TRELLIS_COMFYUI --quant Q4_K_M
   if ($LASTEXITCODE -ne 0) { throw "Resolve the setup errors above before launching." }
   & 'C:\Apps\MTBStudioX\MTBStudioX Editor.exe'
   ```

   The runtime check verifies the selected files, confirms that Aero-Ex resolves both decoders and both GGUF models to those files, imports the pipeline in isolated Python and identifies the CUDA device. It runs no inference and cannot confirm available GPU memory is sufficient. Use the same precision in setup, verification and the editor. The editor reads these environment variables at startup. Start it in the same session. Removing the variables disables access. Use only trusted code, as the local process runs with your account permissions. Offline flags for Hugging Face libraries are not a network sandbox.

| Precision | Total model files, including DINOv3 |
| --- | ---: |
| Q4_K_M | 3.89 GB |
| Q5_K_M | 4.21 GB |
| Q6_K | 4.54 GB |
| Q8_0 | 5.16 GB |

These are disk sizes. GPU memory requirements vary. The two GGUF files for each profile share the same decoders, configuration and vision encoder. Files live under `models/Trellis2`, with [DINOv3](https://huggingface.co/Aero-Ex/Dinov3) under `dinov3/facebook/dinov3-vitl16-pretrain-lvd1689m`. The worker checks SHA-256 on each run. Move conflicting flat files or mismatched files aside before repeating setup. Setup checks existing files before fetching missing ones. An offline run lists all missing files. With downloads enabled, setup checks each new file before fetching the next.

## Generate

Save a project, then choose **Character Studio → 3D model → Generate locally → Trellis2-GGUF**. Select the installed precision and a PNG with a visible subject on a transparent background, up to 16 megapixels and 32 MiB. Review the terms and confirm. The worker runs in low-memory mode with tiled decoding. Cancel to discard the job. Jobs time out after 30 minutes.

Orbit the result and choose **Import model** to copy it into the project's character assets. Save and reopen the project to verify persistence. Model and vision revisions, precision and the input pixel digest are stored in the GLB metadata.

## Testing

Run `python -m unittest test_worker test_setup_models` for CPU tests of masking, artifact selection, integrity checks, pipeline arguments and GLB conversion. These use synthetic data. For a hardware check, run the steps above with an eligible GPU and your own image, check orientation, try cancellation and verify the imported file after reopening.
