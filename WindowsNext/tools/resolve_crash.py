#!/usr/bin/env python3
"""Turns a crash report's "Location: <module>+0x<offset>" into a function name.

Usage: resolve_crash.py <crash-....txt> <MTBStudioX Pro.map>

Use the .map file from the same build version as the report (the fast build
artifact has it; the PDB in the symbols ZIP serves Visual Studio and WinDbg).
Prints the decorated symbol, the offset into it and the object file.
"""
import re
import sys


def load_map(path):
    base = None
    symbols = []
    with open(path, encoding="latin-1") as f:
        for line in f:
            m = re.search(r"Preferred load address is ([0-9a-fA-F]+)", line)
            if m:
                base = int(m.group(1), 16)
                continue
            m = re.match(r"\s*[0-9a-fA-F]{4}:[0-9a-fA-F]{8}\s+(\S+)\s+([0-9a-fA-F]{16})\s+[fi ]*\s*(\S.*)$", line)
            if m:
                symbols.append((int(m.group(2), 16), m.group(1), m.group(3).strip()))
    symbols.sort()
    return base, symbols


def resolve(offset, base, symbols):
    target = base + offset
    best = None
    for address, name, obj in symbols:
        if address > target:
            break
        best = (address, name, obj)
    if best is None:
        return None
    return best[1], target - best[0], best[2]


def main(argv):
    if len(argv) != 3:
        print(__doc__.strip())
        return 2
    report = open(argv[1], encoding="utf-8", errors="replace").read()
    m = re.search(r"Location: (.+)\+0x([0-9A-Fa-f]+)", report)
    if not m:
        print("The report has no module+offset location (the address was outside a loaded module).")
        return 1
    module, offset = m.group(1), int(m.group(2), 16)
    base, symbols = load_map(argv[2])
    if base is None or not symbols:
        print("That file does not look like an MSVC linker map.")
        return 1
    found = resolve(offset, base, symbols)
    if not found:
        print(f"{module}+{offset:#x} is before the first symbol in the map.")
        return 1
    name, into, obj = found
    for key in ("Version", "Exception"):
        k = re.search(rf"{key}: (.+)", report)
        if k:
            print(f"{key}: {k.group(1)}")
    print(f"{module}+{offset:#x} = {name} + {into:#x}  ({obj})")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
