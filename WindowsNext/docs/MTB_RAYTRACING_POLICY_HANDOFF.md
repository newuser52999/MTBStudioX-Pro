# Ray tracing policy repair — 2026-12-16 Perth

Source provenance: Google AI Studio draft `mtb_raytracing_capabilities.hpp` supplied by the owner in chat, followed by Codex local policy repair and independent regression probes. Based on PR #68 head (MOAT migration handoff), not main.

## Scope
Standalone header-only policy; no actual DXR/Vulkan/HIP RT/FSR calls, no native backend, no CMake registration or renderer integration. No changes to AppShell, Editor, CI, installer or main.

Original draft compiled with GCC in C++17/C++20 with strict warnings, but five of eight independent checks failed: Radeon 890M and NVIDIA FSR Ray Regeneration eligibility, Vulkan FSR Ray Regeneration eligibility, disabled RT still selected HIP, and extension-only profiles could select unavailable HIP. This patch:
- Separates verified SDK capabilities for Ray Regeneration and Radiance Caching; conservatively gates the known RDNA4 DX12 profile and leaves features off by default. These are input flags supplied by the caller, not hardware probes.
- Requires base graphics APIs, prioritizes DXR on Windows-oriented profiles when both APIs are advertised, and separates offline HIP availability from active rendering. The explicit disable behaviour supersedes the original draft tests expecting HIP as the primary backend while disabled.
- Accepts a live RT memory budget when the caller has one; zero is meaningful. Retains the conservative 25% UMA heuristic when real budget data is absent. The caller must supply non-overlapping budget data and not treat 32 GB system RAM as dedicated VRAM.
- Retains tier and scale recommendations as heuristics only. Do not double-apply the recommended scale with FSR or the quality governor.

## Evidence
Local GCC native host compiler, C++17 and C++20, `-O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`: 16 independent policy assertions pass under each standard (exit 0). C++20 ASan/UBSan also passes (exit 0; leak detection disabled). Mock profiles only; no MSVC, HIP SDK, GPU, FSR SDK, Windows or renderer run.

Reproduce from repository root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/mtb_raytracing_capabilities_test.cpp -o rt_test && ./rt_test
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/mtb_raytracing_capabilities_test.cpp -o rt_test && ./rt_test
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer WindowsNext/Tests/mtb_raytracing_capabilities_test.cpp -o rt_test_asan && ASAN_OPTIONS=detect_leaks=0 ./rt_test_asan
```

Sources:
- https://gpuopen.com/amd-fsr-rayregeneration/
- https://gpuopen.com/manuals/fsr_sdk/techniques/denoising/
- https://gpuopen.com/amd-fsr-radiancecaching/
- https://gpuopen.com/hiprt/

Next: integrate real device, live budget, and individual SDK capability queries; align original quality/governor/wrapper tests with repaired semantics (not included here). Validate native backends and performance on the HX 470 and supported discrete GPU before activation. 
