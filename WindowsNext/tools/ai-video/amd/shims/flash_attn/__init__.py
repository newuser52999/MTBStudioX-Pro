"""AMD / CPU stand-in for the CUDA-only `flash_attn` package.

Many video-model repos (Wan, HunyuanVideo, Open-Sora, FramePack ...) do
`from flash_attn import flash_attn_func` or `flash_attn_varlen_func`, and the
real package only builds for NVIDIA CUDA. This module gives the same two
functions on top of PyTorch's own scaled_dot_product_attention, which runs on
ROCm (AMD Radeon, reported by PyTorch as device "cuda") and on the CPU.

Put the folder that contains this `flash_attn` directory first on PYTHONPATH
(see ../README.md), and do NOT install the real flash-attn on AMD.

Supported: dropout_p, softmax_scale, causal, window_size (sliding window),
grouped-query / multi-query attention (fewer K/V heads than Q heads),
return_attn_probs=False. Not supported (raises): alibi_slopes.
Layouts match flash-attn: flash_attn_func q,k,v = (batch, seqlen, heads, dim);
flash_attn_varlen_func q = (total_q, heads, dim), k,v = (total_k, kv_heads, dim)
with int32 cumulative sequence lengths cu_seqlens_q / cu_seqlens_k.
"""
import math
import torch
import torch.nn.functional as F

__version__ = "2.0.0-mtb-amd-shim"
MTB_AMD_SHIM = True


def _expand_kv(q, k, v):
    hq, hk = q.shape[1], k.shape[1]          # (b, h, s, d) here
    if hk != hq:
        if hq % hk:
            raise ValueError(f"query heads {hq} not a multiple of key/value heads {hk}")
        k = k.repeat_interleave(hq // hk, dim=1)
        v = v.repeat_interleave(hq // hk, dim=1)
    return k, v


def _mask(sq, sk, causal, window_size, device):
    left, right = window_size if window_size is not None else (-1, -1)
    if not causal and left < 0 and right < 0:
        return None
    # flash-attn aligns the causal diagonal to the bottom-right when sq != sk.
    i = torch.arange(sq, device=device)[:, None] + (sk - sq)
    j = torch.arange(sk, device=device)[None, :]
    allowed = torch.ones(sq, sk, dtype=torch.bool, device=device)
    if causal:
        right = 0 if right < 0 else min(right, 0)
    if right >= 0:
        allowed &= j <= i + right
    if left >= 0:
        allowed &= j >= i - left
    return allowed


def _attend(q, k, v, dropout_p, softmax_scale, causal, window_size):
    # q,k,v: (b, h, s, d)
    k, v = _expand_kv(q, k, v)
    scale = softmax_scale if softmax_scale is not None else 1.0 / math.sqrt(q.shape[-1])
    left, right = window_size if window_size is not None else (-1, -1)
    if causal and left < 0 and right <= 0 and q.shape[2] == k.shape[2]:
        # Fast path: plain causal, square - lets ROCm use its fused kernel (no mask in memory).
        return F.scaled_dot_product_attention(q, k, v, dropout_p=dropout_p, scale=scale, is_causal=True)
    m = _mask(q.shape[2], k.shape[2], causal, window_size, q.device)
    out = F.scaled_dot_product_attention(q, k, v, attn_mask=m, dropout_p=dropout_p, scale=scale)
    if m is not None:
        empty = ~m.any(-1)                  # query rows with no key to attend to
        if bool(empty.any()):
            # flash-attn returns 0 for them; some SDPA backends give NaN (review fix).
            out = out.masked_fill(empty[None, None, :, None], 0)
    return out


def flash_attn_func(q, k, v, dropout_p=0.0, softmax_scale=None, causal=False, window_size=(-1, -1),
                    softcap=0.0, alibi_slopes=None, deterministic=False, return_attn_probs=False):
    if alibi_slopes is not None:
        raise NotImplementedError("mtb amd shim: alibi_slopes is not supported")
    if softcap:
        raise NotImplementedError("mtb amd shim: softcap is not supported")
    if return_attn_probs:
        raise NotImplementedError("mtb amd shim: return_attn_probs is not supported")
    out = _attend(q.transpose(1, 2), k.transpose(1, 2), v.transpose(1, 2), dropout_p, softmax_scale, causal, window_size)
    return out.transpose(1, 2).contiguous()


def flash_attn_varlen_func(q, k, v, cu_seqlens_q, cu_seqlens_k, max_seqlen_q=None, max_seqlen_k=None,
                           dropout_p=0.0, softmax_scale=None, causal=False, window_size=(-1, -1),
                           softcap=0.0, alibi_slopes=None, deterministic=False, return_attn_probs=False,
                           block_table=None):
    if alibi_slopes is not None or softcap or return_attn_probs or block_table is not None:
        raise NotImplementedError("mtb amd shim: alibi/softcap/attn_probs/block_table are not supported")
    cq = cu_seqlens_q.tolist(); ck = cu_seqlens_k.tolist()
    if len(cq) != len(ck):
        raise ValueError("cu_seqlens_q and cu_seqlens_k differ in length")
    out = torch.empty_like(q)
    for n in range(len(cq) - 1):
        qs = q[cq[n]:cq[n + 1]].transpose(0, 1).unsqueeze(0)     # (1, h, s, d)
        ks = k[ck[n]:ck[n + 1]].transpose(0, 1).unsqueeze(0)
        vs = v[ck[n]:ck[n + 1]].transpose(0, 1).unsqueeze(0)
        out[cq[n]:cq[n + 1]] = _attend(qs, ks, vs, dropout_p, softmax_scale, causal, window_size)[0].transpose(0, 1)
    return out


def flash_attn_qkvpacked_func(qkv, dropout_p=0.0, softmax_scale=None, causal=False, window_size=(-1, -1), **kw):
    return flash_attn_func(qkv[:, :, 0], qkv[:, :, 1], qkv[:, :, 2], dropout_p, softmax_scale, causal, window_size, **kw)


def flash_attn_kvpacked_func(q, kv, dropout_p=0.0, softmax_scale=None, causal=False, window_size=(-1, -1), **kw):
    return flash_attn_func(q, kv[:, :, 0], kv[:, :, 1], dropout_p, softmax_scale, causal, window_size, **kw)
