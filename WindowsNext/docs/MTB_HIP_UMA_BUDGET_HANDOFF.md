# HIP compute UMA reservations — 17 December 2026 Perth

## Provenance / ownership

Stacked on #83 exact head 19054ca4863f25f40a2ac8dc7b238adf4eac1b2b,
inheriting owner-derived #77, HIP ownership #72 and UMA ledger #71.
Verified exact baseline blobs:
- mtb_uma_memory_manager.hpp f28f611824b2c9a4b584f8e5866475eda0123002
- mtb_hip_compute_provider.hpp 47053b55298efad9a0dfa4f0f70e1d5733e82a16
- mtb_hip_compute_provider.cpp 1878b872937553c70fe3762eb61e1ab488d4955f
- mtb_uma_memory_manager_test.cpp 9a2368c738410d24058bd7fe6bca9eae1cf9f054
- mtb_hip_compute_provider_test.cpp 702bda9e803accd8e4f1faefa12125c96d62b38f

Checked #71/#72/#77/#80/#83, issue #14, coordination and checklist,
no overlapping HIP-UMA reservation branch/PR, provider path absent on
main, codex/windows-integrated and Claude/work branches. NPU candidate
codex/ryzen-ai-npu-inference-validation-20261217 had no changes beyond
#77 at inspection and has been left untouched. #80 remains alternative
broadphase evidence; no duplicate physics or LSR work.

## Implementation / contract

Previously the HIP provider had no connection to the UMA ledger; even
when a live budget was zero, its buffer/staging allocations ignored it.
New optional ComputeConfig::uma_budget takes a shared initialized
MtbUmaMemoryManager. Caller must confirm selected adapter is UMA and
supply that adapter's correct live/estimated budget, plus store the
shared ledger independently of the provider. Do NOT enable for
discrete adapters. A native ledger configuration restricts selection
to its preferred device index; no silent selection of a different GPU.
CPU and generic AMD routes without a ledger are unchanged.

- Reserve before physical device or CPU-host buffer allocation.
  Use one pinned serial-aware allocation per buffer, tagged by route.
  Injected simulated transport uses logical GPU reservation for policy
  tests only; no native telemetry or hardware claim. CPU staging has
  a separate CPUHost reservation during actual execute_or_fallback.
- On ordinary physical allocation failure with no live allocation, drop
  the reservation. If an allocation fails with a non-null pointer and
  its attempted physical release fails, conservatively retain the
  charged bytes and pinned record.
- Move-only buffers carry original session/ID/serial through moves and
  shutdown/reinitialization. Free the actual resource before removing
  ledger record; ambiguous hardware release leaves it charged even
  after shutdown. Owner must retain ledger and only reconcile retained
  records after independently confirming physical release. No automatic
  eviction of in-flight buffers. Tests explicitly free fake allocations
  but simulate failed release status; native ambiguity is not resolved.
- Staging memory is physically destroyed before its reservation is
  released, even on exception. GPU cap rejection can select the explicit
  CPU callback only if policy allows; host staging itself must fit
  global budget. No partial output on denied or failed execution.
  A bookkeeping failure after successful staging publication is
  reported via budget_release_failures rather than pretending no
  output was published. Stale serial cannot erase a reused record.
- Budget rejections and release accounting failures have distinct
  telemetry/error codes. Reserve ID above live allocation IDs under
  serialized ownership; reject at UINT64_MAX rather than overwrite.
  Ledger safety assumes callers do not externally release pinned
  in-use records. No thread-safety or reentrant callback support.

Only buffer payload sizes and provider-owned staging are accounted.
Caller-owned input/output, driver/stream overhead, allocator overhead,
NPU model residency, kernel workspace and engine world snapshots still
require independent owner accounting. No change to DXGI probing,
eviction plan execution, MTBX native configuration, or full engine.
No speedup, hardware compatibility or native memory measurements claimed.

## Verification

GCC 14.2.0 Linux optimized C++17 and C++20 (-Wall -Wextra -Wpedantic
-Wconversion -Wshadow -Werror) and C++20 ASan/UBSan (leaks disabled):
each 105 inherited UMA + 78 inherited HIP + 87 new HIP/UMA checks
passed. Checks cover reservation before allocation, existing ledger
entries, active charge limits, move/shutdown/foreign buffer, allocation
rollback/ambiguity, release failure, staging admission/cleanup,
fallback policy, stale serial, uninitialized/no-budget compatibility
and thrown CPU callback. Patch applied to local exact source baseline
and all three output files compared byte-identical.

Native HIP SDK and target hardware unavailable, no MSVC/Windows build.
Claude: wire a shared confirmed-UMA ledger for the exact HIP adapter,
NPU/renderer owners and MTBX executor via coordinated integration;
use real process memory budgets and actual resource-fence checks.
Register test separately only through authorized CMake/CI owner.
Run strict native device tests and Windows app integration before
enabling automatic use. No main, prior branch, CMake, CI, AppShell,
Editor or packaging changes; candidate only, do not merge blindly.
