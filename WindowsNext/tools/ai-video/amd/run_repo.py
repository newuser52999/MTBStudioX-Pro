"""Run a model's own repo script on AMD with the CUDA-only parts swapped out.
    python run_repo.py <repo folder> <script.py> [script args...]
Example (Wan 2.2 5B):
    python run_repo.py Wan2.2 generate.py --task ti2v-5B --size 1280*704 --ckpt_dir ./Wan2.2-TI2V-5B --offload_model True --convert_model_dtype --t5_cpu --prompt "..."
What it changes, for this process only (nothing is installed or edited):
  * flash_attn  -> the PyTorch SDPA stand-in in ./shims (works on ROCm and CPU)
  * xformers    -> hidden, so repos take their plain-PyTorch attention path
  * device      -> AMD GPU via torch.cuda (ROCm); if none, the script is stopped unless MTB_ALLOW_CPU=1
"""
import os, sys, runpy, importlib.abc
HERE = os.path.dirname(os.path.abspath(__file__))

class _Hide(importlib.abc.MetaPathFinder):
    names = {'xformers'}
    def find_spec(self, name, path=None, target=None):
        if name.split('.')[0] in self.names:
            raise ImportError(f'{name} hidden by MTB AMD runner (CUDA-only)')
        return None

def main():
    if len(sys.argv) < 3:
        print(__doc__); return 2
    repo, script = os.path.abspath(sys.argv[1]), sys.argv[2]
    sys.path.insert(0, os.path.join(HERE, 'shims'))
    sys.meta_path.insert(0, _Hide())
    os.environ.setdefault('PYTORCH_HIP_ALLOC_CONF', 'expandable_segments:True')
    import torch
    if not torch.cuda.is_available() and os.environ.get('MTB_ALLOW_CPU') != '1':
        print('No AMD GPU visible to PyTorch - run mtb_amd_check.py. (MTB_ALLOW_CPU=1 to force CPU, very slow.)')
        return 1
    os.chdir(repo)
    sys.path.insert(0, repo)
    sys.argv = [script] + sys.argv[3:]
    runpy.run_path(os.path.join(repo, script), run_name='__main__')
    return 0

if __name__ == '__main__':
    sys.exit(main())
