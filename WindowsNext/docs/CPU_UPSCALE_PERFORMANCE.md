# CPU RGBA resize performance — 2026-12-16

## Scope and provenance

Base: `codex/windows-integrated` at `ac29402fc8f2a5c092c55ddd17db0beb33529528`.
Original `WindowsNext/Source/Core/cpu_upscale.hpp` blob:
`309b381b43de923b4c47e6c1148882070484b5aa`.
The source and focused test were identical on main, Claude's physics branch,
work/four-engine-completion, and the integration branch when checked.
No AppShell, renderer, CMake, CI, packaging, or provider policy changes.

The bilinear resize recalculated both coordinate axes per destination pixel.
The new implementation caches the two horizontal byte offsets and fraction
once per output column, computes vertical sampling and row addresses once
per output row, and writes sequential RGBA pixels. The interpolation
expression, edge clamping, std::lround, all four channels, dimension checks,
alias safety, and transaction-on-failure semantics are retained. Extra memory
is O(destination width), capped by the existing 16384-pixel dimension limit.
CPU-only: no changes to AMD/DX12/NPU support or graphics quality.

## Validation

Linux x86_64, Intel Xeon Platinum 8573C reported by /proc/cpuinfo,
GCC 14.2.0, shared execution environment. The original focused test passed
before the patch. The extended focused test covers 3,960 dimension
combinations against the original interpolation formula, including alpha,
one-pixel axes, downscaling, upscaling, identity scaling, invalid input
without output mutation, and source/destination aliasing.

- C++17 and C++20 focused build/test: PASS at `-O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`.
- Existing upscale_runtime_test and upscale_selection_test: C++20 strict build/test PASS.
- ASan + UBSan at `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`: PASS with `ASAN_OPTIONS=detect_leaks=0`. LeakSanitizer itself could not initialize under the execution environment's ptrace restriction; leak checking is not claimed.
- Native Windows/MSVC, AMD Ryzen 7800X3D, GPU/NPU and whole-app verification: not run.

Reproduce focused tests from repository root:

```bash
mkdir -p /tmp/mtb-upscale-tests
for standard in c++17 c++20; do
  g++ -std=$standard -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    WindowsNext/Tests/cpu_upscale_test.cpp -o /tmp/mtb-upscale-tests/cpu_upscale
  /tmp/mtb-upscale-tests/cpu_upscale || exit 1
done
for name in upscale_runtime upscale_selection; do
  g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    WindowsNext/Tests/${name}_test.cpp -o /tmp/mtb-upscale-tests/"$name"
  /tmp/mtb-upscale-tests/"$name" || exit 1
done
```

## Benchmark

One warmup per implementation followed by seven alternating-order runs,
median wall-clock resize time including allocation, GCC 14.2.0 C++20 `-O3`.
Deterministic RGBA input; byte equivalence checked on every paired run.

| Source → output | Baseline | Optimized | Time reduction | Speedup |
| --- | ---: | ---: | ---: | ---: |
| 640×360 → 1280×720 | 47.65 ms | 27.76 ms | 41.74% | 1.72x |
| 1280×720 → 1920×1080 | 136.63 ms | 65.84 ms | 51.81% | 2.07x |
| 1920×1080 → 3840×2160 | 703.93 ms | 327.27 ms | 53.51% | 2.15x |
| 1920×1080 → 640×360 | 23.34 ms | 12.67 ms | 45.71% | 1.84x |

Reproduce the standalone benchmark from repository root (baseline commit
must be available locally):

```bash
mkdir -p /tmp/mtb-upscale-baseline
git show ac29402fc8f2a5c092c55ddd17db0beb33529528:WindowsNext/Source/Core/cpu_upscale.hpp \
  | sed 's/namespace mtb::upscale/namespace baseline::upscale/' \
  > /tmp/mtb-upscale-baseline/cpu_upscale_baseline.hpp
g++ -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
  -I/tmp/mtb-upscale-baseline WindowsNext/benchmarks/cpu_upscale_benchmark.cpp \
  -o /tmp/mtb-upscale-baseline/benchmark
/tmp/mtb-upscale-baseline/benchmark
```

These are microbenchmark results on one environment, not delivered-app FPS,
GPU performance, or target-PC guarantees. Even after this optimization, CPU
4K resize is not real-time on this environment.

## Claude / integration handoff

The existing CMake targets register cpu_upscale_test, upscale_runtime_test,
and upscale_selection_test; no new registration is needed. Review the PR,
run these existing targets in Windows x64 Release with MSVC, run native
CPU fallback and preview smoke checks, benchmark on the owner's AMD system,
and integrate only after the agreed review/build checks. The standalone
benchmark is deliberately not registered as a timing-sensitive CI test.
