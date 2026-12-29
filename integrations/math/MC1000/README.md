# MTB Mathematical Intelligence Core — MC1000

## Purpose

MC1000 is the long-term capability target for one compact shared mathematical foundation. "MC1000" is a roadmap name, not a claim that 1,000 algorithms, 1,000 models, a theorem prover, or trained weights already exist.

## Architecture

- One allocation-free, header-only C++17-compatible numerical foundation.
- Twelve specialist domains are catalogued; each remains at Catalogued maturity until independently implemented, tested and integrated.
- Existing specialist implementations remain the source of truth until a parity review proves the shared primitive equivalent. Do not replace or duplicate the LSR, MTBX, rendering, generator or AI algorithms merely to centralize them.
- Teacher models may provide research examples, but their weights and runtime are not dependencies of MC1000.
- CPU reference is mandatory. AMD HIP acceleration is optional and must be checked against the CPU reference.
- No CUDA dependency, network calls, model downloads, or automatic weight mutation.

## Current foundation primitives

- finite-value validation and explicit result statuses;
- checked scalar division;
- overflow-resistant 3D norm and normalization using hypot;
- FMA-assisted dot product and interpolation;
- Neumaier compensated summation;
- symmetric positive-definite 3x3 solve using Cholesky.

## Twelve specialist domains

Linear algebra; nonlinear solvers; optimization; differential equations; geometry; probability/statistics; physics; rendering; image; video; audio; procedural generation.

All twelve are catalogued only. Each domain requires a named workload, high-precision/reference comparison, edge-case tests, performance/memory evidence, and integration review before maturity can advance.

## Roadmap sequencing

Implement and certify the shared MC1000 foundation first. Then work down the capability ladder in descending order (MC999, MC998, … toward MC100), treating each number as a capability milestone rather than a separate model. For each milestone, reuse the certified foundation and add only a missing, measurable capability. Apply certified improvements to existing consumers in reverse dependency order: specialist generators and rendering/animation/physics modules first, shared engine interfaces next, and Hybrid AI orchestration last. This avoids destabilizing the core while consumers are still being audited.

## Acceptance gates

1. Strict C++17 and C++20 compilation with warnings as errors.
2. Deterministic CPU tests and sanitizers where available.
3. Numerical error budgets stated per operation; no universal accuracy claim.
4. No hidden allocation or external runtime dependency in the foundation.
5. Existing engine tests remain green before any consumer is migrated.
6. HIP parity is reported separately and never inferred from CPU results.
7. Maturity changes only with recorded evidence and source hashes.

## Current limitations

This first package is a small numerical foundation, not the completed MC1000 roadmap. It does not yet contain a full matrix package, arbitrary-precision arithmetic, nonlinear root suite, optimizer, ODE integrator, formal theorem prover, learned weights, or generator-specific solvers.

## First-pass local verification record

- Strict GCC 14.2 and Clang 17 builds were run for C++17 and C++20 with `-O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -fsanitize=undefined -fno-sanitize-recover=all`.
- The mirrored standalone harness passed all four compiler/standard combinations.
- Coverage included the twelve-domain catalogue invariant, checked division, robust norm/normalisation, dot product, compensated summation, interpolation, SPD Cholesky solve, asymmetric-matrix rejection, non-positive-definite rejection and 10,000 seeded SPD systems with known solutions.
- This local harness was reconstructed from the committed source; it is not a substitute for compiling the exact repository test target on Windows/MSVC. Exact-source Windows CI and MSVC remain outstanding.

## AMD compute for WindowsNext

The optional accelerator loads the system OpenCL 1.2 runtime. It accepts AMD
GPU devices (vendor 0x1002) only in production. The OpenCL headers are in
`../opencl`. No SDK, HIP installation, model downloads or driver changes are
required to build the application.

* In WindowsNext select GPU and click **Test selected upscaler**. A successful
  AMD dispatch says **AMD OpenCL resize succeeded**. Import an image, set the
  output dimensions and resize. A failed AMD attempt uses the existing DX12
  route if available. Forced GPU never silently switches to CPU. Automatic
  keeps a ready DX12 path, tries AMD for CPU-selected outputs of at least
  65,536 pixels, and keeps CPU fallback. Explicit CPU and NPU bypass OpenCL.
* The image kernel uses centre-aligned bilinear sampling of four independent
  channels. Its CPU comparison permits one level per 8-bit channel. Output
  dimensions are bounded by 16,384 per side and by the device memory budget.
* The MC1000 Compute::project API normalizes batches of surface normals and
  computes signed dot products. It uses double precision, chunks of 65,536,
  and CPU for fewer than 4,096 vectors or an unavailable or failed dispatch.
  The vector kernel requires FP64 support including denormals, FMA, round to
  nearest and nonfinite values. Image scaling can run without FP64. This API
  is separate from the ray intersection code and does not replace physics.
* The first use compiles and checks each kernel independently. Run
  `mtb_amd_check.exe --require-amd` from the Release test folder on the PC.
  This compares both paths with the CPU, including 1080p to 4K and reverse,
  and checks 131,075 projections with exact status and absolute tolerance
  1e-12 per component for the test axis. The 1080p to 4K resize benchmark
  measures 120 calls after five warm-up runs, including transfers and readback.
  It reports median, p95, p99, worst time and calls over 1000/120 ms.
  Other timings are single samples. A pass confirms correctness. It does
  not certify game frame rates or refresh rates. Exit 0 confirms both paths,
  1 indicates a test failure and 2 indicates incomplete device support.
  With no argument the CI test allows fallback. The test-only --software
  flag explicitly selects a CPU OpenCL device for kernel validation.

## HM and HM AML

The frame loop keeps the allocation-free floating-point core. The CPU and
OpenCL projection paths use compensated products and sums. The CPU path
reference also preserves small positive exit distances for surface rays.
Floating-point overflow and underflow remain possible.

For offline calculations, build the separate MathChecks target
`mtb_hm_math`. The C++17 header `hm_decimal.hpp` implements exact signed
finite decimals using dynamically allocated digits. Time and addressable
memory limit input and result sizes. Multiplication can take quadratic
time. Use plain decimals without exponents. Division is outside this API.

Enter one operation per line, or run `mtb_hm_math --batch < input.txt`
to avoid shell argument limits. Batch mode stops on the first invalid line
and returns a nonzero exit code.

- `add 0.1 0.2` returns 0.3
- `sub 1 .001` returns 0.999
- `mul -2 3.25` returns -6.5
- `sum 10000000000000000 1 -10000000000000000` returns 1
- `dot 2 3 4 5` returns 26. Adjacent numbers form each product.

CMake probes for a post-C++23 dialect when it advertises cxx_std_26.
On MSVC it also checks /std:c++latest when necessary and requires a
language version newer than C++23. The full regression suite exercises
the calculator through standard input, including a 100,000-digit carry.
The native Windows engine, calculator and compute check use that mode
when available. MathChecks also runs its five baseline checks under C++26
in addition to C++17 and C++20. This can include preview compilers.
Configure with `-DMTB_ENABLE_CXX26=OFF` to keep the original standards.
