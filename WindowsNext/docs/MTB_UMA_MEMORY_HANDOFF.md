# MTBStudioX Pro — UMA budget ledger candidate (2026-12-16)

Provenance: owner-provided Google AI Studio `mtb_uma_memory_manager.hpp` and regression-test drafts in the development conversation; independently repaired and tested here. New isolated module based on quality-governor PR #70, not a replacement of an existing integrated allocator. No protected build or application files changed.

## Accounting contract
- Default 32 GiB / 6 GiB reserve / 16 GiB GPU allowance is an **estimated reference policy**, not a device probe or a guaranteed amount of usable memory. Never add shared GPU memory or BIOS carveout to physical RAM.
- Host probe requires separate evidence of UMA; it does not synthesize a DXGI result. Unknown memory and real zero availability are different. Feed actual same-snapshot OS available bytes and independently measured own resident bytes already included in the OS used count, or leave the latter zero (conservative). Never substitute tracked/reserved virtual allocations for measured resident bytes.
- `live_gpu_budget_bytes` is the total allowance for the process, not remaining free memory. Zero is valid. The renderer supplies a measured budget from its actual adapter and reconciles segment/accounting semantics before feeding the policy. This module does not implement DXGI adapter probing.
- One logical allocation ID per physical resource, no duplicate accounting of aliases; domains mark a single owning category. No claim that the ledger captures all driver, OS or other-process memory. GPU-specific pressure and aggregate pressure drive the more conservative scale recommendation.
- Use an explicitly serialized owner thread or external lock. This object is intentionally non-copyable/non-movable; its ledger owns no actual CPU/GPU/NPU allocations.

## Required integration
1. Initialize only after confirming UMA, with real inputs when available. Do not apply UMA accounting to a discrete adapter.
2. Preflight capacity and choose eligible victims with `plan_eviction_for_allocation`, or request proactive release using `plan_eviction_up_to`. Planning does not mutate state. An impossible plan returns an error without touching allocations.
3. The owner must revalidate a plan under serialization before releasing resources, wait for all GPU/NPU fences or other outstanding uses, and call `confirm_eviction(id, serial)` only after successful release. A confirmation adjusts bookkeeping, not hardware; it cannot independently verify a real release. Skip/replan if a resource is still in use. CriticalPinned resources are excluded. Reused IDs receive new serials.
4. Admit the new allocation via `track_allocation`, then perform the actual allocation; on physical allocation failure roll back the reservation with `release_allocation(id, serial)`. Obtain serial from `allocation_serial(id)`. For ordinary successful releases use the same serial-aware operation, including pinned resources. Do not reinitialize while records remain. Pressure updates never silently evict records.
5. Pass the recommended scale as a limit/input to the separate quality governor, not a competing direct render-scale writer. Live budget can fall below active usage; keep accurate accounting and shed resources through the owning providers. CPU admissions remain governed by global headroom even if the GPU partition is over its cap.

Intentional API changes from the unintegrated draft: remove destructive auto_evict_on_pressure and evict_up_to behavior, replace with non-mutating plans and explicit owner confirmations; explicit serial-aware release; replace guessed DXGI fields with optional live budget and explicitly named estimate. Failed admissions never mutate the ledger. Caller must handle standard allocation exceptions; this is not a no-throw allocator.

## Executed test record
GCC 14.2.0 (Debian), Linux, direct compilation; each run printed `PASS: 105 UMA checks`.
- C++17: PASS, `-O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`.
- C++20: PASS, same flags.
- C++20 AddressSanitizer + UndefinedBehaviorSanitizer: PASS, `-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer`, `ASAN_OPTIONS=detect_leaks=0` (leak checking not run).

From WindowsNext:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror Tests/mtb_uma_memory_manager_test.cpp -o uma_test
./uma_test
```

No MSVC, real HX 470, DXGI, HIP, NPU, app build, performance, or actual GPU eviction testing performed. The isolated test is not yet registered in CMake. Keep draft until integration owner reviews and runs Windows validation.
