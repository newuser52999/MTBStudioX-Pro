import pathlib, subprocess, sys
core = pathlib.Path("WindowsNext/Source/Core"); out = pathlib.Path("out"); out.mkdir(exist_ok=True); bad = 0
base = ["cl", "/nologo", "/std:c++20", "/EHsc", "/O2", "/W4", "/WX", "/permissive-", "/utf-8", f"/I{core}", "/Foout\\"]
def run(cmd, t=120):
    try: r = subprocess.run(cmd, capture_output=True, text=True, timeout=t); return r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired: return "timeout", ""
for t in sorted(pathlib.Path("WindowsNext/Tests").glob("blueprint_*.cpp")):
    c, log = run(base + [str(t), f"/Feout\\{t.stem}.exe"]); r = "-"
    if c == 0: r, log = run([f"out\\{t.stem}.exe"])
    print(f"TEST {t.stem}: build={c} run={r}", flush=True); bad += c != 0 or r != 0
    if c or r: print(log[-2500:])
for h in sorted(core.glob("blueprint_*.hpp")):
    f = out / (h.stem + "_h.cpp"); f.write_text(f'#include "{h.name}"\nint main(){{}}\n')
    c, log = run(base + ["/c", str(f)]); print(f"HEADER {h.name}: {c}", flush=True); bad += c != 0
    if c: print(log[-1500:])
sys.exit(bool(bad))
