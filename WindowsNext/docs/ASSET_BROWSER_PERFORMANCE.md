# Asset browser pagination performance — 2026-12-16

Base: `codex/windows-integrated` at
`ac29402fc8f2a5c092c55ddd17db0beb33529528`.
Original browser header blob: `7c8dcdfa6469b3fe1d393dc1f7f65c19adadd188`.
Original focused test blob: `b136c45339210f16b8d230c8f782afd3594af080`.

Main and Claude's physics branch had identical versions of these two files
when inspected; these browser files were not present on work/four-engine-completion.
Open asset catalog/import repairs are separate; this patch does not change
the catalog or decode queue.

## Change

The old search collected matching pointers, allocated and lowercased whole
names for each comparison, then sorted the entire result, including records
not on the requested page. This implementation compares case-folded unsigned
bytes directly and partitions before/after the requested page using
std::nth_element; it sorts only the selected page. The ID tie-break and
reverse sort behavior are unchanged. Empty/out-of-range pages return before
sorting. Invalid sort values keep insertion order, as before. The limit cap,
filtering, result pointers and asset catalog data remain unchanged.
No persistent index, copied asset records or new external dependencies.
The pointer collection still requires O(number of matches) memory; text
filtering still creates lowercase temporary strings. No memory-use percentage
or disk-loading acceleration is claimed.

## Validation

Linux x86_64, Intel Xeon Platinum 8573C reported by the execution environment,
GCC 14.2.0. The original focused test passed before the change.
Expanded test compares 5,000 query combinations with the original full-sort
reference on 1,500 assets: all four sort orders and invalid sort value,
engine/kind/state filter combinations, name/path/hash search, case ties,
non-ASCII bytes, duplicate names, nonmonotonic IDs, empty results, page cap,
large offset and pointer identity. All matched totals, ordered record pointers
and pagination fields.

- GCC C++17 and C++20 at `-O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -Wno-error=misleading-indentation`: PASS.
- The exception is necessary because the unchanged stage_objects.hpp,
  stage_physics_bridge.hpp and sim_make_asset_catalog.hpp dependencies emit
  pre-existing misleading-indentation warnings. No changes to those files.
- ASan and UBSan at `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`: PASS with leak detection disabled (environment ptrace limitation).
- Windows/MSVC, target AMD PC and live UI performance remain unverified.

Focused build/test reproduction:

```bash
set -e
for st in c++17 c++20; do
  g++ -std=$st -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    -Wno-error=misleading-indentation WindowsNext/Tests/sim_make_asset_browser_test.cpp \
    -o /tmp/mtb_asset_browser
  /tmp/mtb_asset_browser
done
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  WindowsNext/Tests/sim_make_asset_browser_test.cpp -o /tmp/mtb_asset_browser_san
ASAN_OPTIONS=detect_leaks=0 /tmp/mtb_asset_browser_san
```

## Benchmark

20,000 deterministic synthetic asset records; pages limited to 100. GCC
14.2.0 C++20 -O3. One warmup and seven alternating-order timed runs per
workload; each run performs five searches and captures total plus ordered
page IDs. All paired outputs matched. Reported time is median total for five
searches, including filter/collection/selection/result construction.

| Workload | Baseline | Optimized | Time reduction | Speedup |
| --- | ---: | ---: | ---: | ---: |
| Name ascending first page | 579.15 ms | 40.91 ms | 92.94% | 14.16x |
| Name ascending middle page | 581.22 ms | 128.28 ms | 77.93% | 4.53x |
| ID descending first page | 1.86 ms | 0.50 ms | 73.27% | 3.74x |
| Filtered name descending page | 71.32 ms | 45.18 ms | 36.66% | 1.58x |

These are synthetic microbenchmark results, not measured whole-studio load
times. Actual page speed depends on data distribution, locale, query and PC.

Reproduce benchmark with the base revision available in Git:

```bash
set -e
mkdir -p /tmp/mtb_asset_baseline
git show ac29402fc8f2a5c092c55ddd17db0beb33529528:WindowsNext/Source/Core/sim_make_asset_browser.hpp \
  | sed -e 's/AssetSort/BaselineAssetSort/g' -e 's/AssetBrowser/BaselineAssetBrowser/g' \
  > /tmp/mtb_asset_baseline/sim_make_asset_browser_baseline.hpp
g++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
  -Wno-error=misleading-indentation -I/tmp/mtb_asset_baseline -IWindowsNext/Source/Core \
  WindowsNext/benchmarks/asset_browser_benchmark.cpp -o /tmp/mtb_asset_baseline/benchmark
/tmp/mtb_asset_baseline/benchmark
```

## Integration handoff

The existing CMake foreach list includes sim_make_asset_browser and
the regression glob covers the source; no CMake edit needed. No Claude-owned
AppShell, main.cpp, CMake, CI, packaging or catalog changes. Review and run
Windows x64 Release tests and verify actual asset browser filtering, sorting
and pagination on target PC before integration. Benchmark deliberately not
registered as a timing-sensitive regression.
