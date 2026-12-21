# MTB LSR Pro RESTIR-23B.1–23C.4 (isolated CPU candidate)

© 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.

**HOLD for production.** This is a source-level repair/adaptation of the
owner-supplied conversation MIS/DI/GI, path-tracing and test drafts, not a
replacement renderer or a claim of full ReSTIR. The duplicated/truncated
paste was consolidated into the two headers and one test; the original
conversation has not been imported as a separate source archive.

## Dependencies and ownership

Physics base `5e958fceb0591ec49180c485e113de1f3e6fb81f` (Issue #14,
197 comments observed, PARALLEL_WORK and WORK_SPLIT reviewed). No
`mtb_bvh_ccd.hpp` or existing ReSTIR file was found in inspected physics,
main, integrated or graphics reconciliation trees. The four-engine tree
query failed; its branch head was retrieved. Open PRs reviewed, including
LSR bridge #79, FSR #74, capability #69, integration #92, UMA #71 and geometry
#104. No ReSTIR PR returned by search. Physics baseline has 11 successful
workflow runs (3 pushes and 8 PRs) and 12 successful check runs; not evidence
for this candidate.

This module **requires** the exact existing LSR BVH and BSDF from graphics
reconciliation `222f1417d3f96eb9b3ab9132f20471efd2e58f85`. Do not copy or
replace those files. Use the recovered checkouts via MTB_LSR_CORE; reconcile
with Claude before runtime integration. They were retrieved and local Git
blob hashes matched:

- lsr_path_reference.hpp: 286a12bd3acc339a0d8bc242475a0a55efad5d2c
- lsr_path_bvh.hpp: eb0a6d1e581d1818617c7700a5650e2a529b8b52
- lsr_path_bsdf.hpp: 40b7e5b3c3dea1202f87aaffd3c8d2658e6e971a

No existing engine, editor, AppShell, root CMake, CI, persistence or project
format files edited. New module-only CMake does not register with application.

## Implementation

- PCG32, overflow-checked count/weight, zero-weight draw counting, scale
  sum and M together, explicit selected-valid flag; normalized PDF wrapper
  uses existing BSDF power heuristic. Area-to-solid-angle conversion tested.
- Fresh DI uses uniform triangle selection with rejection instead of modulo,
  area derived from the existing BVH triangles, area-measure RIS, unoccluded
  Lambertian integrand rho/pi * Le * cosReceiver*cosLight / distanceSquared,
  and a final BVH shadow query even for the canonical candidate. DI-only
  does not multiply by MIS weight because no competing BSDF estimator is
  included. Existing BSDF MIS remains unchanged.
- Diagnostic buffers expose actual DI, indirect, emission and HDR separately.
  Immutable previous history and immutable fresh spatial proposals, bounded
  unique neighbors, explicit frame/scene revision invalidation, finite UV
  and previous position/normal check. Caller must increment scene revision
  on scene/material/light/camera cut changes. Static simple reuse can be
  biased with support changes and correlated proposals; no pairwise MIS
  or generalized optimal unbiased ReSTIR claim.
- GI: real diffuse secondary NEE, no fake radiance, no direct emitter
  double-count. Only one diffuse secondary bounce, no GI path reuse, no
  GI Jacobian acceptance or full GI convergence claim.
- No per-pixel heap allocation, caller-pre-admitted double-buffer bytes,
  sizing/refusal tested. No independent UMA ledger; caller must reserve
  actual capacity and overlap in existing owner ledger. Logical size does
  not include allocator overhead; no production 32 GB hardware claim.
  CPU-only, no CUDA, HIP optional at future backend level, V9 untouched.

## Reproduction and measured evidence (22 Dec Perth)

GCC 14.2.0, CMake/CTest 4.5.1 on Linux. Define CORE to the reconciled
WindowsNext/Source/Core directory. From the module directory:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DMTB_LSR_CORE="$CORE"
cmake --build build-release
ctest --test-dir build-release -V
cmake -S . -B build-san -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMTB_LSR_CORE="$CORE" -DMTB_RESTIR_SANITIZERS=ON -DCMAKE_CXX_FLAGS=-fno-pie -DCMAKE_EXE_LINKER_FLAGS=-no-pie
cmake --build build-san
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir build-san -V
```

Both builds include -Wall -Wextra -Wpedantic -Werror -Wconversion -Wshadow;
sanitizer executable linked libasan.so.8 and libubsan.so.1. Both CTest runs
1/1 PASS, 127799 checks/0 failures, 0.03s release and 0.16s sanitized.
Leak-enabled CTest exited 8: LeakSanitizer fatal under ptrace. Leak checking
not verified. No sanitizer diagnostic in leak-disabled lane. Recovered
original lsr_path_reference_test, lsr_path_bvh_test, lsr_path_bsdf_test
also each compiled with strict GCC C++20 -O2 -DNDEBUG and exited 0.

Independent double midpoint square-light reference, separate from production
integrand and BVH: 16/32/64/128 grids respectively 1.180262507466,
1.179847973634, 1.179744411763, 1.179718525765. Floor upward, emission
downward, 8 units² per light triangle, light contributions summed.

| 8 seeds × 64 frames × 16 pixels | Fresh DI | Static reuse DI |
| --- | ---: | ---: |
| Mean | 1.179711820977 | 1.179808995658 |
| Relative error | 0.00000568 | 0.00007669 |
| Across-seed standard error | 0.000977014 | 0.000652234 |
| Max DI W | 36.335358777 | 36.482606006 |
| Max HDR | 1.587999727 | 1.717168884 |

Each sweep also rendered reverse traversal, with exact tested diagnostic
and reservoir W/count parity. Analytic occluder, empty light, invalid
projection, missed history, scene revision, rejected allocation, PDF/count
overflow and sampling frequency tests passed. Diffuse wall indirect mean
0.129150561030; not a GI accuracy comparison.

Claude handoff: reconcile BVH/BSDF first, preserve existing LSR provider
and shared UMA ownership, then confirm source authority, add pairwise MIS
and GI path reuse with independent tests, wire runtime and actual Windows
MSVC/AMD GPU tests. No MSVC, GPU, HIP, full app build or production claims.

## Source SHA256

```text
2fa5a79a23f1a2e9edbcf626c4aa828dd6585671687a740719e9483f0ed14552  mtb_restir_mis.hpp
c6f8a21873288d6a8d39d01e10e7a384126eeec03624d68b861ce982e49cd76c  mtb_restir_path_tracer.hpp
1b05bdf39849fedc11c4121617acedfd63a2155c557a9a609418ae4b12d248bc  test_restir_mis.cpp
e2582e6b558ae9799e6e8fa2de35dbe6822cebf055796b31e62d0e8ec37ef1ea  CMakeLists.txt
```
