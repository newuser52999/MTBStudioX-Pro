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

## RESTIR-23D follow-up — reference GI and common-support reconnection

Supersedes the GI limitations and three changed source hashes in the initial
23B/C record above; original DI acceptance numbers remain unchanged. This is a
candidate on the same isolated draft PR #105, not a new runtime renderer.
Refreshed Issue #14 (198 comments), PR #105 open/draft, physics and graphics
heads unchanged, ownership/checklist reviewed. Sonar bot reported a passed
quality gate on the earlier commit with 0% new-code coverage; this is not
native build evidence. All three recovered graphics header blobs still match.

- A GI reservoir now stores the source density in **secondary surface area**
  measure: p_A = p_omega * cos_secondary / distance_squared. The destination
  physical Lambertian integrand uses both cosines and distance attenuation.
  Source W is already in the common area measure, so multiplying an
  additional reconnection Jacobian is wrong. No arbitrary Jacobian clamp.
- Count missed, backfacing or zero outgoing-radiance fresh paths as M=1.
  Final receiver-to-secondary segment checks visibility through existing BVH.
- Opt-in `Config::gi_reuse` (default OFF) pools current fresh and at most one
  previous-frame fresh proposal, plus bounded unique fresh spatial neighbors.
  Previous and current initial proposals remain immutable during shading.
  Never feed the selected/combined GI reservoir back into the pool.
  Reprojection and scene revision use the existing history invalidation.
  One Lambertian secondary bounce only, stochastic direct NEE at the
  secondary surface. This requires common nonzero path support across sources;
  distance/normal gates cannot establish that in general. No pairwise MIS,
  arbitrary-scene unbiasedness or recursive reuse claim. No new geometry,
  GPU/V9/physics/UMA authority or dependency.

Independent 4D midpoint diffuse transport reference (two diffuse cosine
geometry factors and light emission; no shared renderer integrand, BVH,
RNG or reservoir) over two unobstructed parallel area patches. The light
faces away from the primary receiver, so actual direct output is zero.
Grid 16: 0.025384374989; 32: 0.025395273489; 64: 0.025397998085.
Two pixels * 4096 frames * eight independent seeds = 65536 primary GI
evaluations per mode, plus identical reverse traversal repetitions.

| GI indicator | Fresh | Fresh pool |
| --- | ---: | ---: |
| Mean | 0.025295217552 | 0.025295412825 |
| Relative error | 0.00404680 | 0.00403911 |
| Across-seed SE | 0.000201802659 | 0.000254944995 |
| Reused pixels | 0 | 65524 |
| Zero initial draws | 50195 | 50195 |

The pooled mode did not demonstrate a variance advantage in this experiment
(the measured across-seed SE is larger). Leave it optional. Both passed a
preselected 5% relative-error tolerance. Tested area conversion, reconnection
weight equivalence, zero count normalization, recursive-input refusal,
backface/degenerate density, actual shadow rejection, revision clearing,
finite GI, history count and exact reverse traversal parity. An isolated
mutation multiplying an extra area differential in GI reuse yielded 4 failures
(exit 1), including 45.089602% relative error, proving this gate detects the
double-Jacobian error. Mutation was not committed.

Actual GCC 14.2.0 C++20 strict CMake 4.5.1 / CTest verification using the same
commands above, with separate build directories:
- Release, 652132 checks / zero failures, CTest 1/1, 0.54 s, exit 0.
- ASan+UBSan RelWithDebInfo, linked libasan.so.8/libubsan.so.1, 652132 checks /
  zero failures, CTest 1/1, 1.80 s, exit 0. Leak detection disabled due prior
  host ptrace blocker; leaks not verified.
- Original 127799 DI/scenario checks retained and unchanged DI output.

Memory consequence: GCC sizeof(Pixel)=624, sizeof(GiReservoir)=112;
logical double-buffer bytes 2,587,852,800 at 1920x1080 and 10,351,411,200 at
3840x2160, excluding allocator overhead and overlap. This is unacceptable
as a production full-resolution default on the 32 GB shared-UMA minimum.
Caller preadmission remains mandatory; actual hardware/ledger not tested.
Next: compact structure-of-arrays/half-resolution GI, actual shared ledger
integration, support-aware generalized RIS/pairwise MIS and native Windows
validation. No change to Claude-owned files or root CMake.

Current changed source SHA256:
```text
1ff8aa8faafbcef72d4b889f829edd800abb09082ff5a4f402efcd8b5cd6a7ec  mtb_restir_mis.hpp
33f2f290704c639c2fec7c415cddc2e365ec5fbb6da3c7883a5d90e988c6bb1b  mtb_restir_path_tracer.hpp
6e2095fff7d410ee0f65ae38b1972e8e69ade4147ba38c71600d2f3d2aee7110  test_restir_mis.cpp
```
