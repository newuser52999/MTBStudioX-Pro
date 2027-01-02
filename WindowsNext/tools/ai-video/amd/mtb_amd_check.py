"""MTB AMD self-check. Run inside the venv after install:
    python mtb_amd_check.py            (checks the GPU, then runs a real attention + conv test)
    python mtb_amd_check.py --cpu-ok   (passes on a machine with no GPU, for testing this script)
Exit 0 = ready, 1 = problem (the message says which).
"""
import os, sys, time, json
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'shims'))

def main():
    cpu_ok = '--cpu-ok' in sys.argv
    report = {}
    try:
        import torch
    except ImportError:
        print('FAIL PyTorch is not installed in this Python. Run the install script first.'); return 1
    report['torch'] = torch.__version__
    report['hip'] = getattr(torch.version, 'hip', None)
    report['cuda_build'] = torch.version.cuda
    if report['cuda_build'] and not report['hip']:
        print('FAIL this is an NVIDIA CUDA build of PyTorch, not the AMD ROCm build. '
              'Something replaced it (usually a requirements.txt). Re-run the install script.'); return 1
    gpu = torch.cuda.is_available()           # ROCm PyTorch reports AMD GPUs through torch.cuda
    report['gpu'] = gpu
    if gpu:
        p = torch.cuda.get_device_properties(0)
        report['device'] = p.name
        report['arch'] = getattr(p, 'gcnArchName', '?')
        report['gpu_memory_gb'] = round(p.total_memory / 2**30, 1)
    elif not cpu_ok:
        print('FAIL no AMD GPU visible to PyTorch. Check the Adrenalin driver version, then the install log.')
        print(json.dumps(report, indent=1)); return 1
    dev = 'cuda' if gpu else 'cpu'
    dt = torch.float16 if gpu else torch.float32

    import flash_attn
    report['flash_attn'] = flash_attn.__version__
    if not getattr(flash_attn, 'MTB_AMD_SHIM', False):
        print('WARN a real flash_attn package was found ahead of the AMD shim; the shim folder must be first on PYTHONPATH.')
    from flash_attn import flash_attn_func
    import torch.nn.functional as F
    torch.manual_seed(1)
    q = torch.randn(1, 1024, 8, 64, device=dev, dtype=dt)
    k = torch.randn(1, 1024, 8, 64, device=dev, dtype=dt)
    v = torch.randn(1, 1024, 8, 64, device=dev, dtype=dt)
    out = flash_attn_func(q, k, v, causal=True)
    # independent reference in float32 with an explicit mask
    qf, kf, vf = (t.float().transpose(1, 2) for t in (q, k, v))
    s = qf @ kf.transpose(-1, -2) / 8.0
    s = s.masked_fill(torch.ones(1024, 1024, dtype=torch.bool, device=dev).triu(1), float('-inf'))
    ref = (s.softmax(-1) @ vf).transpose(1, 2)
    err = (out.float() - ref).abs().max().item()
    report['attention_max_error'] = err
    tol = 2e-2 if gpu else 1e-4
    if not err < tol:
        print(f'FAIL attention result is wrong on {dev} (max error {err:.3g}, allowed {tol})')
        print(json.dumps(report, indent=1)); return 1
    x = torch.randn(1, 16, 8, 64, 64, device=dev, dtype=dt)          # a small video-model style 3D conv
    w = torch.randn(16, 16, 3, 3, 3, device=dev, dtype=dt)
    if gpu: torch.cuda.synchronize()
    t0 = time.perf_counter()
    for _ in range(5):
        y = F.conv3d(x, w, padding=1)
    if gpu: torch.cuda.synchronize()
    report['conv3d_ms'] = round((time.perf_counter() - t0) / 5 * 1000, 2)
    if not torch.isfinite(y).all():
        print('FAIL conv3d produced NaN/inf'); return 1
    print(json.dumps(report, indent=1))
    print('READY' if gpu else 'PASS (CPU only - no AMD GPU here, the GPU path is not tested)')
    return 0

if __name__ == '__main__':
    sys.exit(main())
