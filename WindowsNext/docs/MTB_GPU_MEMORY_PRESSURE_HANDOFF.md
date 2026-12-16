# MTB LSR Pro — GPU memory pressure policy

Source provenance: owner-supplied MemoryPressureSnapshot, evaluate_memory_pressure,
and FSR HysteresisConfig / update_memory_pressure drafts, conversation
2026-12-16. This portable repair is intentionally separated from uncompiled
DXGI and FidelityFX code. Base: PR #63, commit
47577de82a6e233a250b71986fa016254b6715b7.

## Behaviour
- Distinguish unknown, stale and live budgets per segment, no divide by zero.
- Compare integer usage against budget for over-budget even when a double ratio
  rounds to 1.0.
- UMA uses local segment pressure alone; no summing or double-counting memory.
- Discrete adapters use the higher valid segment ratio. Low nonlocal pressure
  alone cannot authorize a quality upgrade without a valid local sample.
- Default thresholds 85% downgrade after three new samples and 60% recovery
  after twelve. These are provisional configurable policy values, not frame
  counts or hardware limits. Duplicate/out-of-order sequences cannot advance
  dwell. Invalid or stale data and middling pressure interrupt dwell.
- Results recommend a quality step; they do not allocate resources, adjust
  resolution, dispatch GPU work or implement DXGI queries.

## Local verification
GCC 14.2.0 Linux. Standalone C++17 and C++20 release builds with
-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror
compiled without diagnostics and both executables exited 0.
C++20 ASan + UBSan build and executable exited 0 with leak checks disabled.
Test covers zero and maximum unsigned budgets, exact thresholds,
over-budget, independent segment freshness, UMA policy, repeated and
out-of-order samples, hysteresis reset, invalid thresholds and absent local
data. Tests use explicit require checks and remain active in Release.

    g++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/mtb_gpu_memory_pressure_test.cpp -o /tmp/mtb_gpu_memory_pressure_test
    /tmp/mtb_gpu_memory_pressure_test
    g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/mtb_gpu_memory_pressure_test.cpp -o /tmp/mtb_gpu_memory_pressure_san
    ASAN_OPTIONS=detect_leaks=0 /tmp/mtb_gpu_memory_pressure_san

## Integration
Keep isolated until review. The live DX12 adapter should query each segment's
budget separately, label missing or stale values, and increment sequence only
on a newly collected sample. Reset policy upon adapter/session replacement.
Use one controller per adapter/session; a host must serialize calls.
Forward accepted recommendations to the existing upscaler only at safe
frame boundaries and after validating the selected mode and allocation limits.
Existing Core/upscale_runtime.hpp and Core/cpu_upscale.hpp remain unchanged.
The remainder of the owner's DX12/HDR10/FSR and telemetry drafts is not
included here; actual SDK dispatch and renderer integration are not claimed.
Claude owns AppShell, Editor, CMake, CI and packaging, so register the new
test and run Windows/MSVC and live hardware validation in coordinated work.
No protected source changes or main edits.
