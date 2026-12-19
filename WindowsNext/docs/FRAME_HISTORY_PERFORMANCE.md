# Frame-history percentile performance — 2026-12-16

Base: `codex/windows-integrated` at
`ac29402fc8f2a5c092c55ddd17db0beb33529528`.
Baseline header blob: `5a47cd761aece3bd16f9067e183776d00b45fe01`.
Baseline test blob: `39fd8c22f0b1024b6200b4352dda472e63d5b0e8`.

Main, Claude's physics branch and the CPU-upscale optimization branch had
the same header and test when checked. The work/four-engine-completion
header differs only in the stats mean accumulation implementation; retain
the integration branch's incremental finite mean. No overlapping changes
to percentile selection were observed. Do not replace the newer stats code
when integrating the older branch.

## Change

Previously every nearest-rank percentile copied in chronological order
using ring-index arithmetic and fully sorted up to 240 samples. The new code
uses direct minimum or maximum selection at the extremes and
std::nth_element on a copy for interior percentiles. Retained values occupy
a contiguous array prefix before the ring fills and the entire array after.
The rank calculation is unchanged except for explicit count-to-double
conversion. No cached mutable state, heap allocation, changed history size,
or changes to insertion, stats, CSV output, invalid-input policy or
chronological iteration. The array copy never modifies the history.

## Local test record

Linux x86_64, Intel Xeon Platinum 8573C (reported environment), GCC 14.2.0.
The baseline focused test passed before the change. The expanded test:
- verifies all 101 integral percentiles plus five fractional/invalid
  queries against an independent sorted reference after each of 1,000
  additions, including partial histories, wraps, reset, duplicates;
- verifies chronological sample order and out-of-bounds lookup after
  each addition, plus empty/singleton, invalid and extreme finite inputs;
- passed GCC C++17 and C++20 with
  `-O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`;
- passed AddressSanitizer and UndefinedBehaviorSanitizer with
  `ASAN_OPTIONS=detect_leaks=0` (leak-check initialization previously
  blocked by the sandbox's ptrace environment; no leak-check claim).

Reproduce from repository root:

```bash
set -e
for standard in c++17 c++20; do
  g++ -std=$standard -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    WindowsNext/Tests/frame_history_test.cpp -o /tmp/mtb_frame_history
  /tmp/mtb_frame_history
done
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  WindowsNext/Tests/frame_history_test.cpp -o /tmp/mtb_frame_history_san
ASAN_OPTIONS=detect_leaks=0 /tmp/mtb_frame_history_san
```

## Benchmark

One warmup and seven alternating-order runs, median wall-clock time,
10,000 frame updates per run with p95 and p99 queried after each (20,000
percentile queries). Start with 240 samples. All paired checksums matched.
This is a focused microbenchmark, not a measure of whole-application FPS.

| Workload | Baseline | Optimized | Time reduction | Speedup |
| --- | ---: | ---: | ---: | ---: |
| Variable | 561.38 ms | 56.55 ms | 89.93% | 9.93x |
| Ordered | 162.04 ms | 74.46 ms | 54.05% | 2.18x |
| Constant | 108.79 ms | 34.01 ms | 68.74% | 3.20x |

The benchmark uses the exact original header, renamed only to avoid a
namespace collision. The baseline contains an implicit count conversion,
so the benchmark command omits -Wconversion; the actual optimized focused
test is strict including -Wconversion.

```bash
set -e
mkdir -p /tmp/mtb_frame_baseline
git show ac29402fc8f2a5c092c55ddd17db0beb33529528:WindowsNext/Source/Core/frame_history.hpp \
  | sed 's/namespace mtb {/namespace baseline {/' \
  > /tmp/mtb_frame_baseline/frame_history_baseline.hpp
g++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Werror \
  -I/tmp/mtb_frame_baseline WindowsNext/benchmarks/frame_history_benchmark.cpp \
  -o /tmp/mtb_frame_baseline/benchmark
/tmp/mtb_frame_baseline/benchmark
```

## Integration handoff

Existing CMake target frame_history_test already registered. No CMake,
AppShell, CI, physics or packaging changes; benchmark is standalone, not a
timing-sensitive CI test. Claude: review and run existing Windows x64
Release target and inspect live FPS/percentiles/CSV export on owner's AMD
system before integrating. Native Windows and full application performance
not verified here.
