#!/usr/bin/env python3
"""Turns a crash report's "Location: <module>+0x<offset>" into a function name.

Usage: resolve_crash.py <crash-....txt> <MTBStudioX Pro.map>

Use the .map file from the same build version as the report (the fast build
artifact has it; the PDB in the symbols ZIP serves Visual Studio and WinDbg).
Prints the decorated symbol, the offset into it and the object file.
"""
import os
import re
import sys

MAX_BYTES = 256 * 1024 * 1024


def checked_file(argument, suffix):
    """Only an existing regular file with the expected suffix, inside the
    folder the tool is run from, and under the size limit, is read."""
    base = os.path.realpath(os.getcwd())
    path = os.path.realpath(argument)
    if not path.startswith(base + os.sep):
        raise SystemExit(f"{argument}: run this tool from a folder that contains the file")
    if not path.lower().endswith(suffix) or not os.path.isfile(path):
        raise SystemExit(f"{argument}: expected an existing {suffix} file")
    if os.path.getsize(path) > MAX_BYTES:
        raise SystemExit(f"{argument}: larger than {MAX_BYTES // (1024 * 1024)} MB")
    return path


def map_symbol(line):
    """Parses '0001:00000000  name  0000000140001000 f i  object.obj' without regexes."""
    parts = line.split()
    if len(parts) < 4:
        return None
    segment = parts[0].split(":")
    hexdigits = set("0123456789abcdefABCDEF")
    if len(segment) != 2 or len(segment[0]) != 4 or len(segment[1]) != 8 or not set(segment[0] + segment[1]) <= hexdigits:
        return None
    if len(parts[2]) != 16 or not set(parts[2]) <= hexdigits:
        return None
    rest = parts[3:]
    while rest and rest[0] in ("f", "i"):
        rest = rest[1:]
    if not rest:
        return None
    return int(parts[2], 16), parts[1], " ".join(rest)


def load_map(path):
    base = None
    symbols = []
    base_dir = os.path.realpath(os.getcwd())
    map_path = os.path.realpath(checked_file(path, ".map"))
    if not map_path.startswith(base_dir + os.sep):
        raise SystemExit("The map file must be inside the current folder")
    with open(map_path, encoding="latin-1") as f:
        for line in f:
            m = re.search(r"Preferred load address is ([0-9a-fA-F]+)", line)
            if m:
                base = int(m.group(1), 16)
                continue
            symbol = map_symbol(line)
            if symbol:
                symbols.append(symbol)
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
    base_dir = os.path.realpath(os.getcwd())
    report_path = os.path.realpath(checked_file(argv[1], ".txt"))
    if not report_path.startswith(base_dir + os.sep):
        raise SystemExit("The crash report must be inside the current folder")
    with open(report_path, encoding="utf-8", errors="replace") as f:
        report = f.read(MAX_BYTES)
    m = re.search(r"Location: ([^+\r\n]+)\+0x([0-9A-Fa-f]+)", report)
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
        k = re.search(rf"{key}: ([^\r\n]+)", report)
        if k:
            print(f"{key}: {k.group(1)}")
    print(f"{module}+{offset:#x} = {name} + {into:#x}  ({obj})")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
