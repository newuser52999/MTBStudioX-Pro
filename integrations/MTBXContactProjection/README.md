# MGC-R126A–H — bounded contact projection (review candidate)
Base: claude-physics-development 5e958fceb0591ec49180c485e113de1f3e6fb81f.
Issue #14 and ownership files reviewed. The existing stage_physics_bridge.hpp (2D x/y and 60 Hz), stage_physics_basic.hpp and survival_bridge_motion.hpp are not the proposed 3D capsule CCD authority. Keep their existing behavior. The inspected base/other branch trees lack the supplied standalone CCD headers. Draft FPS movement-provider boundary and fighting/HIP work must not be replaced. This is a small math helper only, not a second world, collider or integration.
 
API: project(desired world displacement, span of contacts in the same time interval).
Normal points from surface toward character. Surface displacement is barycentric contact motion, not velocity. Stable unique feature IDs required. Sort internally. 16 contacts max; no heap, no new allocator, no independent UMA budget. Stack usage bounded; caller-owned span and existing physics world scratch/UMA authority remain the responsibility of the integration.
 
Enumerate independent KKT active subsets of size 0–3; verify every constraint and nonnegative multipliers. Return first acceptable KKT candidate in deterministic ID order. For infeasibility, search positive multiplier certificates of size 2–4, comparing rhs against residual times bounded displacement box (each component <= 1e6). Infeasible means infeasible within that admitted domain, not necessarily globally impossible; do not automatically apply crush damage. Floating-point tolerance 1e-8 in displacement units, 1e-12 pivot threshold, conservative certificate margin 1e-6. Not a certified exact solver: near-singular or out-of-domain solutions may be NumericalUncertainty; caller must treat uncertainty/failure as stop/requery, never free movement. No topology epsilon semantics. No guarantee of binary determinism across compilers/architectures; strict FP mode required. No friction, restitution, TOI, initial overlap or contact persistence implemented. No change to project v9, controller slots or tick cadence. Intended for an existing 120 Hz provider once it supplies certified swept contacts and synchronized time. Re-sweep before committing motion. Existing 60 Hz stage bridge unchanged.
 
## Local evidence (22 Dec 2026 Perth)
GCC 14.2.0, Linux, strict C++20, Release NDEBUG and address+undefined sanitizer lanes each 24,017 checks, zero failures, exit 0. Analytic box/oblique KKT oracle plus contact order bitwise parity. ASan leak detection disabled; no LSan claim. No MSVC, AMD hardware, native 120 Hz replay, CMake/CTest, full build or installer verification. Baseline GitHub CI: 3 push and 8 PR successes on exact base, not these changes.
 
Reproduce from this directory (module-only):
```sh
g++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -ffp-contract=off -fno-fast-math mtbx_contact_projection_regression.cpp -o /tmp/r126-release
/tmp/r126-release
g++ -std=c++20 -O1 -g -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -ffp-contract=off -fno-fast-math -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all mtbx_contact_projection_regression.cpp -o /tmp/r126-sanitize
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 /tmp/r126-sanitize
```
SHA256:
- header 7bc7044d4587c3618594309452ca7a95e5e931ea13fac8071bc585ed8580d142
- regression 3c85bbb5e1bc3bad4cd057051ed9be20a9eac8c8d0f096d4d9a4920078b97c58
 
Claude handoff: review as isolated candidate, confirm actual 3D MTBX authority and shared UMA/scratch, reuse helper only if no equivalent exists. Register focused target and strict FP flags under Claude-owned build/CI, validate conservative CCD, moving transforms, contact manifold and rollback. No main, Editor, AppShell, root CMake or CI modifications.
