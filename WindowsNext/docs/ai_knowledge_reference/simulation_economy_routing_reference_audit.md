# Simulation reference audit: NewGRF, CargoDist, Factorio, Cities and colony schedulers

Date: 2026-12-24
Target: MTBStudioX Pro Hybrid Intelligence reference library; C++20; Project V9; deterministic CPU fallback; AMD-first.
Status: conceptual algorithm review only. No game compatibility or production integration is claimed.

## 1. NewGRF custom consist power and tractive effort

The supplied aggregation is a reasonable abstract model for distributed traction, but it is not sufficient to claim NewGRF callback compatibility.

- Sum power only from vehicles that are actually powered and compatible with the active consist/railtype rules. A vehicle's powered state, power, tractive effort and availability may be callback- or property-dependent; resolve them from the relevant NewGRF/NML specification and pinned OpenTTD source revision.
- Adhesion cap should be calculated from the mass on powered axles and the applicable adhesion coefficient, not automatically from all consist mass. For vehicle i, a useful abstract cap is mu_i * m_i,adhesive * g; sum per-vehicle caps only where the game rules permit.
- Railtype compatibility, powered railtype lists, speed limits and power modifiers are discrete game rules. Model them as validated data/callback outputs, not guessed generic voltage multipliers.
- Keep power (W), force (N), mass (kg), speed (m/s) and game-internal units distinct. The supplied 2.2*power/v expression is not interchangeable with every prior formula and needs dimensional/source validation.

## 2. Cargo aging and refit decay

The proposed `cargo_age_period` override and effective-age expression are unverified. Do not encode them as actual NewGRF callbacks or OpenTTD behaviour without identifying the exact property/callback and source implementation. A generic configurable cargo freshness half-life can be useful in MTB's own simulation, but must be named as an MTB extension and not presented as NewGRF compatibility.

Validation required: exact cargo age unit, update cadence, integer rounding, cargo-specific payment thresholds, refit effects, and behaviour when age periods are zero or outside supported bounds.

## 3. CargoDist / link-graph routing

The gravity equation W_ij = (S_i*S_j)^alpha / (1 + beta*tau_ij^gamma) is a possible demand-generation heuristic, not a verified description of OpenTTD CargoDist. CargoDist's real routing behaviour must be derived from a pinned source revision and documented graph/link semantics.

The supplied Python implementation is not a general multi-hop graph solver:
- It orders stations by dictionary insertion order and routes along that sequence, not by graph shortest path or generalized cost.
- It uses absolute scalar position difference as travel time, not edge travel times.
- It creates only unordered pair demands, so symmetric return flow is assumed rather than solved.
- It increments link load without checking capacity, so it does not allocate/split flow under saturation.
- It labels a value flow_per_month without a monthly time model.
- It does not handle disconnected graphs, directionality, multiple commodities, transfers, path costs, demand conservation or iteration/convergence.

Recommended MTB-native design: explicit directed graph; per-edge travel time/cost/capacity; commodity-specific origins/destinations; demand matrix; deterministic shortest-path or min-cost-flow allocation; residual-capacity constraints; conservation checks; congestion feedback; stable tie-breaking; bounded solver iterations; and a deterministic fallback. Treat symmetric/asymmetric demand as an explicit policy, not an implicit property of all cargo.

## 4. Factorio belt, stack and fluid models

The basic kinematic relation `items/s = lanes * items_per_tile_per_lane * belt_speed` is useful only when the spacing and belt speed units match the game's measured belt movement. The sample's `8 * belt_speed * stack_size` incorrectly multiplies belt transport capacity by inserter stack size: stack inserters affect transfer into/out of belts, not the belt's intrinsic lane throughput. Keep belt capacity and inserter transfer capacity as separate bottlenecks in a flow network.

The sample's fluid pressure equation is an illustrative pressure-gradient model, not a verified Factorio 2.0 fluid-box solver. A production model needs discrete fluid boxes/segments, topology, volume conservation, pump constraints, directionality, update order and source-verified flow rules. Do not infer that all connected pipes form one simple uniform-capacity tank.

Power satisfaction as `min(1, supply/demand)` can be a useful aggregate approximation for an MTB factory sim, but actual machine behaviour depends on power-network satisfaction, priority, consumption and game-specific update semantics. Model generation, demand, priority and machine performance separately; test brownout/recovery feedback.

Do not claim that simply doubling update frequency to 120 Hz preserves deterministic 60 UPS Factorio behaviour. Preserve the authoritative 60 UPS step and use interpolation for rendering, or define a separately calibrated 120 Hz simulation mode with explicit conversion and parity tests.

## 5. Cities: Skylines traffic model

The BPR function is a standard macroscopic traffic assignment approximation; IDM is a microscopic car-following model. They can be combined in an MTB traffic simulator at different levels, but neither formula establishes compatibility with Cities: Skylines' proprietary traffic AI.

Implementation safeguards:
- Bound flow/capacity inputs and define units (vehicles/hour, vehicles/hour/lane, or vehicles/tick).
- Avoid zero/negative capacity and invalid fractional powers.
- IDM requires a positive bumper gap; clamp acceleration to physically meaningful braking/acceleration limits and prevent negative gap/vehicle overlap.
- Define leader selection, lane changes, intersection priority, queues and route replanning separately.
- Use BPR for route cost estimation, not as a substitute for per-vehicle motion.

## 6. RimWorld / Dwarf Fortress multi-rate scheduling

Staggered scheduling is a useful performance pattern, but the proposed 1/120/500-tick cadence and job utility formula are illustrative, not verified game internals. A 500-tick interval at 120 Hz is 4.1667 seconds, but that does not mean a job scan can safely be delayed by that amount in every simulation.

MTB-native scheduler design should assign each subsystem an explicit frequency, priority, maximum work budget, staleness tolerance and deterministic phase offset. Keep authoritative gameplay events and collision-critical work on the required simulation step; stagger expensive perception, utility scoring, ambient diffusion and background planning where semantics allow. Use bounded incremental A* / D* work, job invalidation, cancellation and starvation prevention. Thermal equations need consistent units (heat capacity, conductance, power and seconds); the supplied sample adds a heater term without a complete dimensional model.

## 7. Code sample defects / limitations

- NewGRF EMU examples use guessed vehicle values and a simplified resistance equation; they are synthetic test cases, not NewGRF implementations.
- Cargo age integer conversion must define rounding and validate `cargo_age_period > 0`; current float conversion truncates and can hide edge cases.
- CargoDist sample has no capacity enforcement despite reporting utilization.
- Factorio sample multiplies belt throughput by inserter stack size and uses a simplified coal/power feedback toy model.
- Cities sample computes BPR route time separately from IDM motion; the IDM loop can produce an invalid negative gap and does not model lane changes or junctions.
- Colony sample increments `jobs_completed` every scan without consuming jobs or modelling workers, reachability, reservations or work duration.
- The C++ trio benchmark returns a scalar checksum-like aggregate; it does not assert correctness, conservation, determinism or equivalence to any named game.

## 8. Reusable MTBStudioX Pro components

Retain these as reusable, game-independent reference patterns:
1. Distributed traction aggregation with powered-axle adhesion limits.
2. Configurable cargo freshness/aging policy (clearly labelled MTB-native).
3. Directed multi-commodity flow with capacity constraints and conservation tests.
4. Belt/inserter/factory throughput network with separate transport and transfer capacities.
5. Fluid-network solver with mass conservation and pressure/flow constraints.
6. Power-network satisfaction, priority and brownout/recovery model.
7. Macroscopic route-cost estimation plus microscopic IDM vehicle dynamics.
8. Multi-rate deterministic scheduler with budgets, staleness bounds and starvation prevention.

## 9. Acceptance tests before production use

- Unit and dimensional checks for every physical equation.
- Conservation: cargo generated = cargo delivered + cargo stored + cargo lost/expired; fluid mass conserved; item counts conserved; power energy accounting closes within documented numerical tolerance.
- Routing: disconnected graph, one-way edge, parallel routes, saturated edge, zero capacity, multiple commodities, demand symmetry and deterministic tie cases.
- Vehicle: empty/fully powered consist, mixed powered/unpowered wagons, grade changes, adhesion cap, low-speed/high-speed traction transition and braking.
- Traffic: zero flow, capacity flow, oversaturation, zero gap, stopped leader, emergency braking and lane-change conflict.
- Scheduler: deterministic replay, bounded work, job invalidation, starvation, cancellation and load spikes.
- Compare any claimed game-specific behaviour against source code/docs for a pinned version and record source revision, licence and exact test evidence.

## MTBStudioX Pro integration boundary

Store this document in the AI reference knowledge library. It is not a runtime dependency, training-data claim, or approval to change production game logic. Reusable components must be implemented as isolated, tested MTB-native modules and integrated only after review. Preserve the distinction between source-verified game behaviour, generic scientific algorithms, and illustrative assumptions.