#!/usr/bin/env python3
"""Checks that every regression test is actually built and run.

- Every Tests/<name>_test.cpp has a CMake target: add_executable(<name>_test ...)
  or <name> in a foreach(test_name ...) list in WindowsNext/CMakeLists.txt.
- Every registered name has its Tests/<name>_test.cpp file.
- No name is registered twice.
- Every *_test target in .github/workflows/windows-smoke.yml is registered.

Run from anywhere; exits 1 and lists the problems when something is off.
"""
import pathlib
import re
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

# Blueprint suites are found by a file(GLOB ... Tests/blueprint_*_test.cpp) in
# CMakeLists.txt, so a new one needs no entry of its own.
globbed = set()
if re.search(r"file\(GLOB\s+blueprint_suites\b[^)]*Tests/blueprint_\*_test\.cpp", cmake):
    globbed = {n for n in files if n.startswith("blueprint_")}

problems = []
for name in sorted(files - set(counts) - globbed):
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
for name in sorted(smoke_targets - set(counts) - globbed):
    problems.append(f"windows-smoke.yml builds {name}_test, which CMake does not define")

if problems:
    print(f"{len(problems)} test registration problem(s):")
    for p in problems:
        print("  - " + p)
    sys.exit(1)
print(f"{len(files)} test files, all registered; {len(smoke_targets)} smoke targets, all defined")
