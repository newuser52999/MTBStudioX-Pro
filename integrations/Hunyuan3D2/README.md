# Local Hunyuan3D-2mv in Character Studio

The optional Qt editor integration generates a static, untextured character GLB from PNG views. It runs in a separate Python process on your computer. It does not start a server or send images to an API. The generic Hunyuan3D-2 and texture providers remain disabled. No Tencent code or weights ship with the editor.

## Before enabling

Read the [model license](https://huggingface.co/tencent/Hunyuan3D-2mv/blob/main/LICENSE) and [runtime terms](https://github.com/Tencent-Hunyuan/Hunyuan3D-2/blob/main/LICENSE). The Tencent license excludes the EU, UK and South Korea. Check eligibility, attribution, redistribution and dependency terms before downloading. The editor's restricted-provider policy allows only confirmed noncommercial use. Confirmation applies to one job.

## Local setup

1. Use a trusted Python 3.11 environment with CUDA-enabled PyTorch, Pillow, NumPy, trimesh 4 or later, safetensors and Tencent's [Hunyuan3D-2 shape runtime](https://github.com/Tencent-Hunyuan/Hunyuan3D-2). Follow upstream installation instructions for your GPU. Install hy3dgen into this environment so it is importable in isolated mode. A checkout on PYTHONPATH alone will not work. Test with the environment's Python.

   ```powershell
   python -I -c "import torch, trimesh, PIL; from hy3dgen.shapegen import Hunyuan3DDiTFlowMatchingPipeline; assert torch.cuda.is_available()"
   ```

2. If eligible, obtain the [standard multi-view checkpoint](https://huggingface.co/tencent/Hunyuan3D-2mv/tree/3a761b539b29fe4ff64714813aa9560fd66f5de0/hunyuan3d-dit-v2-mv). With the Hugging Face CLI installed, run this once. The model file is about 4.93 GB. GPU memory needs are additional.

   ```powershell
   hf download tencent/Hunyuan3D-2mv hunyuan3d-dit-v2-mv/config.yaml hunyuan3d-dit-v2-mv/model.fp16.safetensors LICENSE NOTICE --revision 3a761b539b29fe4ff64714813aa9560fd66f5de0 --local-dir C:\Models\Hunyuan
   ```

3. Adapt these paths and launch the editor from the same PowerShell session. Use trusted absolute paths. The interpreter runs local code with your permissions.

   ```powershell
   $env:MTB_HUNYUAN_PYTHON = 'C:\venvs\hunyuan\Scripts\python.exe'
   $env:MTB_HUNYUAN_MODEL = 'C:\Models\Hunyuan\hunyuan3d-dit-v2-mv'
   & '.\MTBStudioX Editor.exe'
   ```

The worker validates both SHA-256 digests on every job, requests offline mode for Hugging Face libraries and uses local safetensors. Keep original file bytes. Fast, turbo, pickle and GGUF files are incompatible. Offline flags do not sandbox third-party Python packages.

## Generate and review

Save your project. Open **Character Studio → 3D model → Generate locally → Hunyuan3D-2mv**. Select a front view and one to three distinct left, back or right views. Use consistent framing and transparent PNG backgrounds, at most 16 megapixels and 32 MiB per image. Confirm eligibility and select **Generate locally**. Cancel to discard the job. A job times out after 30 minutes.

Orbit the preview and select **Import model** to copy the GLB into project assets. Cancel leaves the project unchanged. The GLB includes model revision, license name, weight digest and input pixel digests. There is no automatic rigging or texturing. Save the project after import.

## Verification

Run `python test_worker.py` here with Pillow, NumPy and trimesh to check the worker contract using a test mesh. With eligible hardware, generate from your own views, cancel once, then import, save and reopen to confirm the model persists.
