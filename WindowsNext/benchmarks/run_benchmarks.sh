#!/usr/bin/env bash
# Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
#
# Builds and runs the three before/after microbenchmarks in this folder.
# Each benchmark compares today's header with the exact header from before
# its optimisation, taken from Git history and renamed so both fit in one
# program (see docs/*_PERFORMANCE.md). The generated baseline headers are
# never committed:
#   frame_history_baseline.hpp           (docs/FRAME_HISTORY_PERFORMANCE.md)
#   sim_make_asset_browser_baseline.hpp  (docs/ASSET_BROWSER_PERFORMANCE.md)
#   cpu_upscale_baseline.hpp             (docs/CPU_UPSCALE_PERFORMANCE.md)
#
# Usage, from anywhere inside the repository:
#   WindowsNext/benchmarks/run_benchmarks.sh [output folder]
# Needs git and a C++20 compiler ($CXX, default g++). Exit code is non-zero if
# any build fails or any benchmark finds a difference in results.
set -euo pipefail

repo=$(git rev-parse --show-toplevel)
out=${1:-${TMPDIR:-/tmp}/mtb-benchmarks}
cxx=${CXX:-g++}
base=ac29402fc8f2a5c092c55ddd17db0beb33529528   # codex/windows-integrated before the three optimisations
mkdir -p "$out"

if ! git -C "$repo" cat-file -e "$base^{commit}" 2>/dev/null; then
    echo "Base revision $base is not in this clone; fetch codex/windows-integrated history first." >&2
    exit 2
fi
baseline() { git -C "$repo" show "$base:WindowsNext/Source/Core/$1"; }

baseline frame_history.hpp | sed -e 's/namespace mtb/namespace baseline/' > "$out/frame_history_baseline.hpp"
baseline sim_make_asset_browser.hpp |
    sed -e 's/AssetSort/BaselineAssetSort/g' -e 's/AssetBrowser/BaselineAssetBrowser/g' > "$out/sim_make_asset_browser_baseline.hpp"
baseline cpu_upscale.hpp |
    sed -e 's/namespace mtb::upscale/namespace baseline::upscale/' > "$out/cpu_upscale_baseline.hpp"

# The old headers are compiled as they were; their own warnings are not ours to fix.
flags=(-std=c++20 -O3 -DNDEBUG -I"$out" -I"$repo/WindowsNext/Source/Core")
status=0
for name in frame_history asset_browser cpu_upscale; do
    echo "== $name"
    if ! "$cxx" "${flags[@]}" "$repo/WindowsNext/benchmarks/${name}_benchmark.cpp" -o "$out/${name}_benchmark"; then
        echo "build failed: $name" >&2; status=1; continue
    fi
    "$out/${name}_benchmark" || { echo "results differ or run failed: $name" >&2; status=1; }
done
exit $status
