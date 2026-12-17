# Hardware quality selector / frame-time governor — 2026-12-16 Perth

Source provenance: owner supplied Google AI Studio draft quality selector and governor in chat. Codex adapted both to the repaired ray tracing policy in PR #69 (head ca5b91f80df254d1d215286085a0edb64cb5a9a4). New source and regression tests are independent of protected integration files; no changes to main, AppShell, Editor, CMake, CI or installer. The handoff patch represents the new source and tests for review, not a second application to this branch.

## Decisions
- Keep original conservative memory-based preset tiers (not hardware benchmarks); use live RT budget only when supplied by the caller. Do not enable path tracing by default.
- The quality selector/governor has one global render-scale output. Align the RT recommendation final_render_scale with that value so a consumer must not multiply both. Ray scale remains a separate RT workload hint. Later integration must choose one owner with the FSR and UMA managers, not run multiple independent scale controls.
- Use measured optional CPU/GPU frame timings when available. For high CPU pressure, or unknown bottleneck, do not blindly reduce resolution. The fallback classifier for slow frames with low CPU load is heuristic, not a proof of GPU bottlenecks.
- Use hysteresis, EMA, finite sample validation, bounded scales, saturating cooldown and explicit RT shedding/recovery. CPU EMA startup initially misclassified a sudden saturation spike; the test exposed this and the final repair considers instantaneous CPU pressure as well as EMA.
- When shedding RT, re-evaluate the full capability policy; keep offline HIP availability separate, but clear active backend, RT features and ray scale. User-disabled RT remains off.
- Respect SDK capability flags and existing user intent. No actual device query, renderer resizing, FSR/HIP dispatch or performance gain is claimed.

## Evidence
GCC 14.2.0 local Linux host, strict warning set:
- 23 quality/governor checks pass under C++17 and C++20 (each exit 0).
- 23 checks pass under C++20 ASan/UBSan (exit 0, leak detection disabled).
- Prior 16 RT policy checks pass under both C++17 and C++20.
- Mock frame times and capability profiles only. No Windows/MSVC, live GPU/NPU, FSR or HIP RT SDK tests.

Reproduce from repo root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/mtb_quality_governor_test.cpp -o governor_test && ./governor_test
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/mtb_quality_governor_test.cpp -o governor_test && ./governor_test
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer WindowsNext/Tests/mtb_quality_governor_test.cpp -o governor_san && ASAN_OPTIONS=detect_leaks=0 ./governor_san
```
Next step: supply sanitized CPU/GPU frame-time percentiles and live shared GPU memory budgets from actual renderer, reconcile render-scale ownership, then wire the governor through the integration owner and test Windows, HX 470, and existing Ryzen 7 system. Do not apply this recommendation as a per-frame resource rebuild without safe synchronization.
