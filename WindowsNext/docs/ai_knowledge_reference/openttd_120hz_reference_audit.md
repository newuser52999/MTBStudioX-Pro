# OpenTTD 120 Hz reference — technical audit and integration guidance

Date: 2026-12-24
Target: MTBStudioX Pro, C++20, Project V9, AMD-first, deterministic CPU fallback.
Classification: derived/experimental reference pending source-level verification. This is not an implementation of OpenTTD or its YAPF pathfinder.

## Timing architecture

OpenTTD's cited 27 ms logic tick is not an integer multiple of a 120 Hz render interval (8.333... ms). The ratio is 3.24 render intervals per logic tick, so do not use a fixed every-N-render-frames boundary.

Use an accumulator: add elapsed simulation time, execute canonical logic updates while accumulator >= 0.027 s, keep the authoritative logic step at exactly 27 ms when compatibility is required, and interpolate render transforms between previous/current logic states. If a new engine intentionally simulates at 120 Hz, treat that as a distinct simulation model and recalibrate/test it; it is not automatically equivalent to OpenTTD's 27 ms model.

The sample correctly uses a 27 ms accumulator for its counter, but advances train speed and position independently at 120 Hz. This mixes a 120 Hz continuous approximation with a 27 ms calendar counter; it does not preserve the original 27 ms train physics.

## Train force and acceleration model — issues to resolve

The supplied formulas are useful candidate models, not yet validated OpenTTD source equations.

1. Units are inconsistent/underspecified. The formula labels power as horsepower and force as N, while code converts hp to watts with 745.7. Confirm exact source-game unit conversion and coefficient origin before treating 22 * P / (10 * v) as physical SI.
2. The written acceleration equation divides by 4m; the C++ code divides by 4 * mass_t * 1000. These differ unless m is explicitly tonnes and the factor 1000 is part of unit conversion. Derive one coherent unit system.
3. The written resistance formula uses per-car slope terms, but code collapses them into 60 * slope_frac * total_mass_t. This loses per-car slope occupancy and assumes one uniform slope across the consist.
4. At zero speed, the code substitutes 1 m/s into the power equation. This is a numerical guard, not a physical low-speed traction model; use adhesive tractive effort until the power-limited regime is reached.
5. Position integration uses updated speed (semi-implicit Euler). State this explicitly and compare against canonical 27 ms integration.
6. Clamp negative speed to zero, but validate braking/grade cases and ensure downhill force cannot produce reverse motion unintentionally.

Recommended state model: SI internally (kg, m, s, N, W), per-vehicle mass/slope/drag data, traction curve, adhesion limit, rolling resistance, aerodynamic drag, grade force, and a documented integration scheme. Store canonical constants and source revision in the reference manifest.

## Cargo payment model

The integer shift >> 16 is a fixed-point scaling operation only if the rate and intermediate multiplication use the game's documented fixed-point convention. The code uses int64 for the product, but should also validate non-negative quantities, guard multiplication overflow, define distance semantics, test D1/D2 boundaries and floor 31, and confirm cargo-specific rates/rounding against source or controlled tests.

Distinguish a per-delivery payout from annualized route revenue. Annualization must include loading/unloading, vehicle turnaround, consist capacity, service downtime and cargo availability. The 500–600 tile suggestion is a hypothesis, not a universal optimum.

## Station rating model — status

The supplied station-rating equation is a high-level decomposition. The Python implementation invents simplified coefficients and a daily update loop; it does not reproduce the stated 185-logic-tick cadence (about 4.995 s) or establish the full game's rating calculation.

The code updates once per in-game day rather than every 185 logic ticks, uses an unverified target/rate-of-change rule, adds a constant statue bonus regardless of statue presence, and uses arbitrary production/pickup quantities. Retain it as an illustrative scenario generator only until coefficients and exact timing are source-verified.

## YAPF path-signal / safe-braking model — status

The braking-distance expression v²/(2a) + v*tau is a useful conservative kinematic estimate, but it is not YAPF. It omits track graph search, reservations, train length, block occupancy, signal types, path costs, deadlocks and reservation conflicts.

The 2,048-train C++ benchmark is synthetic: all trains query one shared signal position; block_free is a global periodic boolean; a train can set signal_reserved without a unique ownership token or path reservation; there is no train length, junction graph, opposing route conflict or deadlock detection. Name it synthetic_signal_braking_benchmark, not a YAPF implementation.

A real integration needs graph-based routes, conflict resources, reservation ownership, release rules, train-length-aware occupancy and deadlock tests.

## Verification plan

1. Verify canonical 27 ms updates against a pinned OpenTTD source revision and deterministic scenarios.
2. Verify 120 Hz render interpolation does not alter authoritative state.
3. Compare canonical 27 ms train trajectories with optional 120 Hz reimplementation over flat, uphill, downhill, low-speed and high-speed cases.
4. Unit-test force conversions, traction/power transition, resistance components, per-vehicle grade, speed limits and braking.
5. Unit-test cargo payment at time thresholds, rounding and overflow boundaries.
6. Verify station-rating cadence and every source-derived coefficient.
7. Test multiple trains, opposing routes, junction reservations, train lengths, signal occupancy, deadlocks and recovery.
8. Benchmark 1, 64, 256, 1,024 and 2,048 trains; report p50/p95/p99 tick cost and deterministic hashes.
9. Record source revision, licence, formula provenance, test inputs, expected outputs and measured outputs.

## MTBStudioX Pro reuse

Potential reusable components: fixed-step accumulator with rational/integer time representation; render interpolation decoupled from authoritative simulation; generic transport traction/resistance/grade model; route graph and resource reservation primitives; integer fixed-point economy calculations with checked arithmetic; fleet SoA batching and deterministic benchmarks.

Keep OpenTTD-specific rules separate from generic MTBX vehicle physics. Preserve this audit and the reasons simplified station/pathfinder models are not production-equivalent even if experimental code is later removed.

Status: reference audit recorded; no production runtime integration, source-game compatibility claim, or target-hardware benchmark performed.