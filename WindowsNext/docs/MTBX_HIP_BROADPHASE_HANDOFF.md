# MTBX HIP broadphase candidate — 2026-12-17 Perth

## Provenance and ownership

Independent bounded module built against verified draft #72 (head
164b18b7b6150df6aa84d6b855e1817e0ac005e3), stacked over #71. The original
owner-provided mtb_mtbx_hip_physics.hpp/.cpp/test draft was located by filename
in prior context, not recovered byte-for-byte. This is NOT a reconstruction
or replacement of those files. The new mtbx_hip_broadphase.* filenames keep
the original draft available for later reconciliation. No existing file
modified. No AppShell, Editor, CMake, CI, packaging, or main changes.

Reviewed coordination issue #14, #71/#72, branch/PR searches for HIP, MTBX,
physics and broadphase, PARALLEL_WORK and BUILD_CHECKLIST. Checked the helper
and original physics header paths on main, codex/windows-integrated,
claude-physics-development and work/four-engine-completion (not found);
no overlapping broadphase PR located. The owner has authorized this isolated
AMD workstream; Claude retains ownership of engine/runtime integration.

Exact baseline blobs compiled locally:
- mtb_hip_compute_provider.hpp: 47053b55298efad9a0dfa4f0f70e1d5733e82a16
- mtb_hip_compute_provider.cpp: 1878b872937553c70fe3762eb61e1ab488d4955f

## Contract

Immutable finite ordered AABBs, including degenerate bounds and touching.
Candidate count n*(n-1)/2 uses divide-before-multiply checked arithmetic.
Hard ceiling 4,194,304 candidates; default 1,048,576; default maximum returned
pairs 262,144. Logical payload ceilings are independent of live UMA/device
budgets; this is not a memory-reservation guarantee. The owner must reserve/
release actual GPU resources via the UMA ledger before integrating. This
reference O(n^2) broadphase is for bounded batches, not a scalable spatial
partition or a complete MTBX solver. No narrowphase, integration, static-body
filter, swept AABB or collision resolution is implemented. Body indices are
snapshot-local; engine owns stable body ID mapping and synchronization.

Each HIP work item owns a unique triangular matrix row. No ballots, atomics,
wave-width constants or cross-work-item dependencies. One byte per candidate:
1 disjoint, 2 overlap; zero initialization enables detection of a no-write
kernel or incomplete flag coverage. Invalid flags trigger CPU recomputation
only when policy allows. The flag ABI checks completeness/encoding, not the
semantic accuracy of every valid flag (the trusted kernel is parity tested).
Output is lexicographically ordered. Capacity, invalid bounds or provider
failure never mutates destination; no partial collision pair truncation.
Zero or one valid body succeeds without a compute dispatch. No acceleration
is claimed on empty work. Provider failures fall back via #72's staged CPU
callback; invalid device output falls back in this wrapper. Report the
BroadphaseRun.backend as successful physics route, not allocation backend
or raw provider counter; rejected_device_output records the latter case.
Provider may have recorded a successful transport before flags were rejected,
or before pair capacity was checked. No successful physics result is reported
in either failure case. CPU and simulated modes do not count as genuine GPU
operations. Invalid/missing kernel never silently succeeds on device.

## Verification

GCC 14.2 Linux strict C++17 and C++20 and C++20 ASan/UBSan (leak checking
disabled): each 1,012/1,012 checks passed. Includes checked candidate and
result caps, empty and invalid AABBs, exact contact/degeneracy, deterministic
pair ordering, both fallback policies, fault injection for allocation,
upload, launch, partial download, release failure, missing/no-write/invalid
kernel outputs, and 288 random scenes compared to an independent CPU oracle
using simulated row traversals in 32/64-sized groups. This is simulation only,
not proof of native Wave32/Wave64 operation. Actual compiler/run log separate.
Initial local compile caught an incorrect mock override signature; corrected
before final test runs. No changes to inherited provider.

## Native validation / integration gates (not performed)

Build owner: retain #72 native session ownership. Compile/link optional
mtbx_hip_broadphase_native.hip alongside provider and wrapper with the installed
HIP SDK, matching the actual AMD GPU architecture rather than inferring from
the CPU name. Native smoke refuses fallback and compares ten workloads with
the CPU reference, including wave/block boundaries. Example intended command
from WindowsNext; not executed here:

    hipcc -std=c++17 --offload-arch=gfx1150 -DMTB_HAS_HIP_RUNTIME Source/Core/mtb_hip_compute_provider.cpp Source/Core/mtbx_hip_broadphase.cpp Source/Core/mtbx_hip_broadphase_native.hip Tests/mtbx_hip_broadphase_native_smoke.hip -o mtbx_broadphase_native
    ./mtbx_broadphase_native

Run on actual supported Wave32 and Wave64 targets (adjust architecture and
SDK). Verify MSVC, CMake/CTest registration, GPU memory budget reservation,
runtime step atomicity and body snapshot mapping before use. Benchmark against
CPU before enabling automatically; row imbalance and quadratic work are
known tradeoffs. Native HIP compiler/GPU and MSVC are unavailable here.
No measured GPU speedup, engine integration or application build claimed.

Inherited #72 provider regression rerun from exact source/test blobs: 78/78
checks passed each in strict optimized C++17 and C++20. Source-only patch
round-tripped with git apply --check, git apply, and cmp for all five files.
