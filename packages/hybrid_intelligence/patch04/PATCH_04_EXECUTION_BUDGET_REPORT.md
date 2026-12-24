# Hybrid Intelligence P0 Patch 04 — Execution Budget
Date: 2026-12-24
Branch: codex/hi-p0-patch04-execution-budget-20261224
Base: codex/hi-p0-patch03-uma-lifetime-20261224

## Implemented
- Replaces caller-supplied frozen now_ns deadline checks with a steady_clock deadline created at execution-context construction.
- Adds cooperative cancellation and checkpoints.
- Adds overflow-safe atomic work-unit and token quotas, safe for concurrent stage work.
- Adds a bounded std::pmr::memory_resource that meters current and peak callback allocation bytes and rejects over-budget allocations.
- Adds a stage invocation boundary translating allocation and callback exceptions to explicit budget statuses.
- No third-party dependencies; C++20; zero CUDA.

## Local verification actually performed
Environment: GCC 14.2, Linux x86-64.
- Strict warning C++20 Release build: PASS.
- CMake configure/build: PASS.
- CTest: 1/1 passed.
- Release-active focused checks: 18/18 passed.
- Tests cover elapsed monotonic deadline, cancellation, work/token quota, memory cap, allocator rollback after upstream failure path, and concurrent atomic accounting.

## Important limits
- This is a standalone execution-budget component, not yet wired into the authoritative HybridPipeline or real model callback ABI.
- A cooperative deadline cannot forcibly stop arbitrary in-process code that ignores checkpoints; untrusted/non-cooperative model runtimes must execute in a killable worker process.
- Only allocations routed through the supplied PMR resource are metered. Callback code using ordinary new/malloc or external libraries must be adapted or sandboxed to obtain complete allocation accounting.
- No MSVC, Clang, TSan, Windows full build, GPU/NPU hardware, or full project integration test performed.

## Next
Wire ExecutionContext into the authoritative pipeline and callback interfaces; require metered allocators and checkpoint polling. Move external runtimes into a killable worker process. Add regression coverage against all model load, inference, cancellation and device-loss paths.
