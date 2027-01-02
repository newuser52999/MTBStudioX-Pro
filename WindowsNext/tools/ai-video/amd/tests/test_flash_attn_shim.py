"""Checks the AMD flash_attn stand-in against a plain reference attention
(explicit softmax(QK^T * scale + mask) V, written independently of the shim).
Runs on CPU; on an AMD machine set MTB_TEST_DEVICE=cuda to run it on the GPU.
    python tests/test_flash_attn_shim.py
"""
import math, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'shims'))
import torch
import flash_attn
from flash_attn import flash_attn_func, flash_attn_varlen_func

dev = os.environ.get('MTB_TEST_DEVICE', 'cpu')
torch.manual_seed(0)
fails = 0

def ref(q, k, v, scale, causal=False, window=(-1, -1)):
    # q (b, sq, h, d); k,v (b, sk, hk, d). Reference written from the flash-attn docs.
    b, sq, h, d = q.shape; sk, hk = k.shape[1], k.shape[2]
    rep = h // hk
    out = torch.zeros_like(q)
    for bi in range(b):
        for hi in range(h):
            kh = hi // rep
            s = (q[bi, :, hi] @ k[bi, :, kh].T) * scale
            for i in range(sq):
                ii = i + sk - sq
                for j in range(sk):
                    ok = True
                    if causal and j > ii: ok = False
                    if window[1] >= 0 and j > ii + window[1]: ok = False
                    if window[0] >= 0 and j < ii - window[0]: ok = False
                    if not ok: s[i, j] = -math.inf
            out[bi, :, hi] = torch.softmax(s, -1) @ v[bi, :, kh]
    return out

def check(name, got, want, tol=1e-5):
    global fails
    err = (got - want).abs().max().item()
    ok = err < tol
    fails += not ok
    print(f"{'PASS' if ok else 'FAIL'} {name}: max abs error {err:.2e}")

q = torch.randn(2, 7, 4, 16, device=dev, dtype=torch.float64)
k = torch.randn(2, 9, 4, 16, device=dev, dtype=torch.float64)
v = torch.randn(2, 9, 4, 16, device=dev, dtype=torch.float64)
sc = 1 / math.sqrt(16)
check('plain', flash_attn_func(q, k, v), ref(q, k, v, sc))
check('causal, sq != sk (bottom-right aligned)', flash_attn_func(q, k, v, causal=True), ref(q, k, v, sc, causal=True))
check('sliding window (2, 1)', flash_attn_func(q, k, v, window_size=(2, 1)), ref(q, k, v, sc, window=(2, 1)))
check('custom scale', flash_attn_func(q, k, v, softmax_scale=0.3), ref(q, k, v, 0.3))
kg = torch.randn(2, 9, 2, 16, device=dev, dtype=torch.float64); vg = torch.randn(2, 9, 2, 16, device=dev, dtype=torch.float64)
check('grouped-query (4 q heads, 2 kv heads)', flash_attn_func(q, kg, vg), ref(q, kg, vg, sc))
# more queries than keys, causal: the first rows have no key at all -> 0, like flash-attn (review fix)
qb = torch.randn(1, 9, 2, 16, device=dev, dtype=torch.float64); kb = torch.randn(1, 4, 2, 16, device=dev, dtype=torch.float64)
ob = flash_attn_func(qb, kb, kb, causal=True)
check('sq > sk causal: rows with no key are 0', ob[:, :5], torch.zeros_like(ob[:, :5]))
check('sq > sk causal: the other rows match', ob[:, 5:], ref(qb, kb, kb, sc, causal=True)[:, 5:])
check('causal + window together', flash_attn_func(q, k, v, causal=True, window_size=(3, -1)), ref(q, k, v, sc, causal=True, window=(3, 0)))
qs = torch.randn(1, 8, 4, 16, device=dev, dtype=torch.float64); ks = torch.randn(1, 8, 4, 16, device=dev, dtype=torch.float64)
check('square causal fast path', flash_attn_func(qs, ks, ks, causal=True), ref(qs, ks, ks, sc, causal=True))
from flash_attn.flash_attn_interface import flash_attn_func as f2
check('flash_attn.flash_attn_interface import works', f2(q, k, v), ref(q, k, v, sc))
# varlen: two sequences of different lengths packed together equals running each alone.
q1, q2 = torch.randn(5, 4, 16, dtype=torch.float64, device=dev), torch.randn(3, 4, 16, dtype=torch.float64, device=dev)
k1, k2 = torch.randn(6, 4, 16, dtype=torch.float64, device=dev), torch.randn(4, 4, 16, dtype=torch.float64, device=dev)
v1, v2 = torch.randn(6, 4, 16, dtype=torch.float64, device=dev), torch.randn(4, 4, 16, dtype=torch.float64, device=dev)
cq = torch.tensor([0, 5, 8], dtype=torch.int32); ck = torch.tensor([0, 6, 10], dtype=torch.int32)
got = flash_attn_varlen_func(torch.cat([q1, q2]), torch.cat([k1, k2]), torch.cat([v1, v2]), cq, ck, 5, 6, causal=True)
want = torch.cat([ref(q1[None], k1[None], v1[None], sc, causal=True)[0], ref(q2[None], k2[None], v2[None], sc, causal=True)[0]])
check('varlen, 2 packed sequences, causal', got, want)
# half precision (what the models actually run) against the float64 reference
qh, kh_, vh = q.float().half() if dev != 'cpu' else q.float(), k.float(), v.float()
check('float32 path', flash_attn_func(q.float(), k.float(), v.float()).double(), ref(q, k, v, sc), tol=1e-4)
try:
    flash_attn_func(q, k, v, alibi_slopes=torch.zeros(4)); fails += 1; print('FAIL alibi should raise')
except NotImplementedError:
    print('PASS unsupported alibi_slopes raises instead of silently computing something else')
print('shim version', flash_attn.__version__, 'device', dev)
print('RESULT', 'PASS' if fails == 0 else f'FAIL ({fails})')
sys.exit(1 if fails else 0)
