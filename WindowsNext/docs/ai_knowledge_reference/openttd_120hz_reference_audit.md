# OpenTTD 120 Hz reference set — formula and prototype audit

Date: 2026-12-24
Classification: derived / experimental reference; not a verified reproduction of OpenTTD source behaviour.
Target integration policy: C++20, Project V9, deterministic CPU fallback, AMD-first, zero CUDA.
Scope: documentation only. No production simulation, editor, AppShell, root CMake, or CI changes.

## 1. Timing model

Keep the OpenTTD authoritative game-logic cadence separate from MTB's 120 Hz presentation/physics cadence.

- Newer OpenTTD tick stated in the supplied material: 27 ms (about 37.037 logic ticks/s).
- 74 such ticks span 1.998 s, an approximation of a two-second in-game day.
- Older versions are stated as 30 ms; version-specific behaviour must be checked against the exact source revision.
- A 120 Hz frame is 8.333... ms. The ratio 27 / 8.333... = 3.24 is not an integer substep count. Use a real-time accumulator or rational/integer clock phase; do not execute exactly 3.24 discrete simulation steps per render frame.
- Recommended architecture: advance the authoritative OpenTTD-like logic only when accumulated time reaches 27 ms; render/interpolate at 120 Hz. If a new MTB-native train physics layer is intentionally sub-stepped at 120 Hz, treat that as a new simulation model and validate its outcomes against the authoritative 27 ms reference.

For drift-free scheduling, use integer nanoseconds or a rational tick accumulator rather than repeatedly accumulating an inexact binary floating-point 0.027.

## 2. Train force model — retain as a hypothesis, not as canonical OpenTTD formula

The submitted material proposes drive force capped by adhesive tractive effort and power-limited at speed; rolling, vehicle-count, speed-dependent, aerodynamic and per-car slope resistance; acceleration from net force divided by train mass; and speed clamped to track/vehicle maximum.

This is a useful high-level model, but the numerical coefficients and unit conversions in the supplied equation have not been source-verified. In particular:

1. Define every quantity and unit explicitly. Distinguish horsepower from watts, tonnes from kilograms, km/h from m/s, and game internal units from SI.
2. The expression 22 * P / (10 * v) requires a documented conversion derivation. Do not assume the 2.2 factor is physically or source-code correct.
3. The resistance equation's outer factor of four and the later acceleration denominator's factor of four require independent justification; otherwise they may double-scale the force.
4. The sample uses mass_t * 1000 to convert tonnes to kg, but its force coefficients must be consistent with that conversion.
5. At near-zero speed, use a defined low-speed branch rather than relying only on max(1.0, v).
6. Per-car slope resistance must use each vehicle's actual tile/slope state, not a single average slope fraction, if reproducing game behaviour.
7. Validate acceleration, top speed, stopping distance, and hill-climb time against a pinned OpenTTD version and controlled savegames.

The provided 120 Hz C++ example is a standalone illustrative train model, not a faithful OpenTTD physics port.

## 3. Cargo payment model — provisional

The supplied cargo income expression uses Manhattan station-sign distance, cargo quantity, a base rate, and a piecewise age factor with a floor. Keep the equation as a candidate model only.

Required verification:
- Confirm the exact payment formula and integer arithmetic order from the selected OpenTTD source version.
- Confirm whether distance uses station coordinates, station spread/acceptance, or other route/destination fields.
- Confirm cargo-specific transit-time thresholds and rounding/overflow semantics.
- Confirm the 16-bit fixed-point divisor and any payment caps.
- Test boundary values at D1, D1+1, D2, D2+1, and the minimum time-factor floor.
- Do not infer an optimal 500–600 tile route from the formula alone; service frequency, vehicle capacity, loading, travel time, competition, station rating and infrastructure cost affect profitability.

The current C++ helper's signed int inputs and 64-bit multiplication are not sufficient proof against overflow for arbitrary values. Validate bounds and use checked arithmetic or a wider intermediate where required.

## 4. Station rating model — supplied coefficients are unverified

The station-rating reference says rating updates every 185 logic ticks (approximately 4.995 s), and lists effects for waiting cargo, days since pickup, last vehicle speed, vehicle age and a town statue.

Do not treat the supplied smooth penalties or the Python optimizer's invented update rules as canonical. The Python code uses an illustrative waiting-cargo production rate of 28 units/day; subtracts 120 units on pickup days; applies a hand-authored days penalty; moves rating toward a target by four points/day; and adds a statue bonus unconditionally.

These are scenario assumptions, not evidence of the actual game's station-rating algorithm. Replace them only after extracting the exact versioned source formula and writing golden tests.

## 5. YAPF / path-signal and safe braking

The braking estimate v^2/(2a) + v * reaction_time is a useful conservative kinematic approximation. It is not a reproduction of YAPF or PBS reservation logic.

The supplied 2,048-train benchmark has major simplifications:
- one global block_free boolean, not a graph of blocks and conflict-free path reservations;
- every train can set its own signal_reserved = true when the same global block is free, so mutual exclusion is not enforced;
- no path search, junction topology, signal direction, train length, occupied tiles, reservation ownership, deadlock handling, or path invalidation;
- fixed signal position and periodic availability are synthetic test inputs;
- no station rating or cargo payment is actually simulated despite the benchmark heading.

Treat it as a loop-throughput microbenchmark only. Rename its result accordingly; do not claim YAPF/PBS correctness or fleet-level conflict safety.

## 6. Python route optimizer — required corrections

The attached optimizer uses a simplified train model and synthetic station-rating model. Before relying on its plotted optimum:

- Replace assumed coefficients with values extracted from a pinned source revision.
- Use the exact in-game calendar/time conversion; do not assume 74 ticks/day universally across versions.
- It currently derives real_seconds = ttd_ticks * 0.027 and then annualizes income using 365.25 * 1.998 / real_seconds; document the chosen real-time/game-time mapping and validate it.
- Add loading/unloading dwell time, vehicle capacity, consist length, number of vehicles, service interval, breakdowns, maintenance, infrastructure costs and cargo-specific payment rules if the goal is actual route profitability.
- Ensure the simulation terminates for unreachable targets or non-positive net acceleration; add a maximum simulated-time guard.
- Compare plotted optima with exhaustive discrete route scenarios and report sensitivity, not a single universal best distance.

## 7. Recommended implementation split for MTBStudioX Pro

A. OpenTtdReferenceClock
- Versioned logic tick duration (27 ms / 30 ms profile).
- Integer/rational accumulator.
- Calendar tick and day conversion with version metadata.
- 120 Hz render interpolation, not altered authoritative game cadence.

B. TrainDynamicsExperimental
- SI-unit force model with explicit conversions and per-car consist data.
- 120 Hz fixed step only when MTB-native physics is selected.
- CPU deterministic implementation and reproducible golden scenarios.

C. CargoEconomyReference
- Version-pinned payment formula and integer semantics.
- Unit/property tests at all threshold boundaries.

D. StationRatingReference
- Exact source-derived rating update and cadence.
- No invented coefficients silently promoted to production.

E. RailPathReservation
- Graph-based block/path ownership and conflict tests.
- Braking lookahead as a safety aid, not a substitute for reservation correctness.

## 8. Minimum verification matrix

1. 27 ms and legacy 30 ms clock cadence over long runs; no accumulated drift.
2. 74 logic ticks map to 1.998 s only for the version/profile where that rule applies.
3. 120 Hz render cadence produces no extra/missing authoritative logic ticks.
4. Force-unit dimensional analysis and low-speed behaviour.
5. Flat, uphill and downhill trains; mixed consist with individual car slopes.
6. Cargo payout boundaries at D1/D2 and integer overflow boundaries.
7. Station rating source-derived golden tests at its update boundary.
8. Two or more trains contending for one path reservation; exactly one conflicting reservation succeeds.
9. Junction release, train length, opposing direction, deadlock and stale reservation cases.
10. Route optimizer sensitivity to dwell, capacity, service frequency and costs.
11. Benchmark 2,048 train updates separately from pathfinding correctness.
12. Deterministic repeatability across repeated CPU runs and supported compiler configurations.

## Status

Reference material and prototype audit recorded. No OpenTTD source code was imported, no third-party licence was asserted, and no production integration, source-level verification, compile, or target-hardware benchmark is claimed.
