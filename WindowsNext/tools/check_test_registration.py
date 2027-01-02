#!/usr/bin/env python3
"""Checks that every regression test is actually built and run.

- Every Tests/<name>_test.cpp has a CMake target: add_executable(<name>_test ...)
  or <name> in a foreach(test_name ...) list in WindowsNext/CMakeLists.txt.
- Every registered name has its Tests/<name>_test.cpp file.
- No name is registered twice.
- Every *_test target in .github/workflows/windows-smoke.yml is registered.
- With --ctest-dir <configured build>: every *_test that CTest registers there
  is in the smoke build list (otherwise CTest reports it "Not Run").

Run from anywhere; exits 1 and lists the problems when something is off.
"""
import pathlib
import re
import subprocess
import sys

here = pathlib.Path(__file__).resolve().parent.parent          # WindowsNext
repo = here.parent
cmake = (here / "CMakeLists.txt").read_text(encoding="utf-8")
smoke = (repo / ".github/workflows/windows-smoke.yml").read_text(encoding="utf-8")

files = {p.name[:-len("_test.cpp")] for p in (here / "Tests").glob("*_test.cpp")}

registered = []
for target in re.findall(r"add_executable\(\s*(\w+)", cmake):
    if target.endswith("_test"):
        registered.append(target[:-len("_test")])
for body in re.findall(r"foreach\(\s*test_name\b([^)]*)\)", cmake):
    registered.extend(body.split())
counts = {}
for name in registered:
    counts[name] = counts.get(name, 0) + 1

problems = []
for name in sorted(files - set(counts)):
    problems.append(f"Tests/{name}_test.cpp is never built: add '{name}' to the foreach(test_name ...) list")
for name in sorted(set(counts) - files):
    problems.append(f"'{name}' is registered but Tests/{name}_test.cpp does not exist")
# add_executable inside the foreach loop uses ${test_name}; an explicit
# add_executable plus a foreach entry is guarded by if(TARGET ...), so only
# the same name twice in foreach lists is a real duplicate.
foreach_names = []
for body in re.findall(r"foreach\(\s*test_name\b([^)]*)\)", cmake):
    foreach_names.extend(body.split())
for name in sorted({n for n in foreach_names if foreach_names.count(n) > 1}):
    problems.append(f"'{name}' appears {foreach_names.count(name)} times in foreach(test_name ...) lists")

smoke_targets = set()
# The targets follow --target on one line or on lines of their own.
for line in re.findall(r"--target((?:\s+\w+)+)", smoke):
    smoke_targets.update(t[:-len("_test")] for t in line.split() if t.endswith("_test"))
for name in sorted(smoke_targets - set(counts)):
    problems.append(f"windows-smoke.yml builds {name}_test, which CMake does not define")

if "--ctest-dir" in sys.argv:
    build = pathlib.Path(sys.argv[sys.argv.index("--ctest-dir") + 1]).resolve()  # absolute: never read as a ctest option
    if not (build / "CTestTestfile.cmake").is_file():
        sys.exit(f"{build} is not a configured CMake build folder")
    build = str(build)
    listed = subprocess.run(["ctest", "--test-dir", build, "-N"], capture_output=True, text=True, check=True).stdout
    configured = {m for m in re.findall(r"Test\s+#\d+:\s+(\w+)", listed) if m.endswith("_test")}
    if not configured:
        problems.append(f"ctest -N in {build} listed no *_test tests")
    for t in sorted(configured):
        if t[:-len("_test")] not in smoke_targets:
            problems.append(f"CTest registers {t} but windows-smoke.yml does not build it (it would be 'Not Run')")

if problems:
    print(f"{len(problems)} test registration problem(s):")
    for p in problems:
        print("  - " + p)
    sys.exit(1)
print(f"{len(files)} test files, all registered; {len(smoke_targets)} smoke targets, all defined")
