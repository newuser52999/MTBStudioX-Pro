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
