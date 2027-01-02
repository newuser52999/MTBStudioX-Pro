import sys, torch
try:
    import xformers; print('FAIL xformers imported'); sys.exit(1)
except ImportError as e:
    print('xformers hidden:', e)
from flash_attn import flash_attn_func
import flash_attn
assert flash_attn.MTB_AMD_SHIM
q=torch.randn(1,4,2,8); o=flash_attn_func(q,q,q,causal=True)
print('args', sys.argv[1:], 'out', tuple(o.shape)); open('ran.txt','w').write('ok')
