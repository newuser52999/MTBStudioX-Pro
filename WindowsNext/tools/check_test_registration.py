#!/usr/bin/env python3
"""Checks that every regression test is actually built and run.

- Tests/ contains native tests. Tests/Editor/ contains Qt-only tests.
- Each test has a target and a matching source in its own inventory.
- No name is registered twice.
- Every *_test target in .github/workflows/windows-smoke.yml is registered.

Run from anywhere; exits 1 and lists the problems when something is off.
"""
import pathlib
import re
import sys

here = pathlib.Path(__file__).resolve().parent.parent          # WindowsNext
repo = here.parent
# The optional editor registers its Qt-dependent tests in its own subdirectory.
# Smoke builds leave MTB_BUILD_QT_EDITOR off, so keep their target check separate.
native_cmake = (here / "CMakeLists.txt").read_text(encoding="utf-8")
editor_cmake = (here / "Source/Editor/CMakeLists.txt").read_text(encoding="utf-8")
smoke = (repo / ".github/workflows/windows-smoke.yml").read_text(encoding="utf-8")

def test_files(folder):
    return {p.name[:-len("_test.cpp")] for p in (here / folder).glob("*_test.cpp")}


def registrations(cmake):
    explicit = re.findall(r"add_executable\(\s*(\w+)_test\b", cmake)
    grouped = []
    for body in re.findall(r"foreach\(\s*test_name\b([^)]*)\)", cmake):
        grouped.extend(body.split())
    return explicit, grouped


native, native_groups = registrations(native_cmake)
editor, editor_groups = registrations(editor_cmake)
foreach_names = native_groups + editor_groups
native_targets = set(native + native_groups)
editor_targets = set(editor + editor_groups)

problems = []
for folder, targets in (("Tests", native_targets), ("Tests/Editor", editor_targets)):
    files = test_files(folder)
    for name in sorted(files - targets):
        problems.append(f"{folder}/{name}_test.cpp is never built in its test suite")
    for name in sorted(targets - files):
        problems.append(f"'{name}' is registered but {folder}/{name}_test.cpp does not exist")
for name in sorted(native_targets & editor_targets):
    problems.append(f"'{name}' is registered by both native and editor targets")
# add_executable inside the foreach loop uses ${test_name}; an explicit
# add_executable plus a foreach entry is guarded by if(TARGET ...), so only
# the same name twice in foreach lists is a real duplicate.
for name in sorted({n for n in foreach_names if foreach_names.count(n) > 1}):
    problems.append(f"'{name}' appears {foreach_names.count(name)} times in foreach(test_name ...) lists")

smoke_targets = set()
# The targets follow --target on one line or on lines of their own.
for line in re.findall(r"--target((?:\s+\w+)+)", smoke):
    smoke_targets.update(t[:-len("_test")] for t in line.split() if t.endswith("_test"))
for name in sorted(smoke_targets - native_targets):
    problems.append(f"windows-smoke.yml builds {name}_test, which CMake does not define")

if problems:
    print(f"{len(problems)} test registration problem(s):")
    for p in problems:
        print("  - " + p)
    sys.exit(1)
print(f"{len(native_targets) + len(editor_targets)} test files, all registered; {len(smoke_targets)} smoke targets, all defined")
