# Vehicle Physics Recovery Audit — 2026-12-26

## Status

**Recovered design source; not an integrated engine.** This audit is intentionally documentation-only. No vehicle runtime, CMake registration, shader dispatch, or build integration is claimed.

## Source evidence

- `README.md` at main commit `dabbd837e0304ce19628c711a0babcb6290cfc9e` contains a GLSL 4.30 compute-shader listing titled "12,000 Hz 3D Sparse-Graph Vehicle Physics Compute Shader".
- The listing describes sparse-graph chassis/suspension nodes, anti-roll bars, wheel/tire state, transient longitudinal/lateral slip relaxation, combined-slip Pacejka forces, a viscous rear LSD, wheel spin and a ground-plane contact.
- `BUILD_CHECKLIST.md` at commit `32f10facf496d25d766c4438237ebc902d6e97c4` explicitly records AAA Racing as planned with no engine in Core, and MTBX cloth/soft-body/vehicle physics as incomplete.
- The current Core tree search did not find a dedicated vehicle runtime, Pacejka implementation, suspension solver or vehicle test suite.

## High-risk correctness findings in the recovered shader

1. **Tire-buffer read/write race in LSD coupling.** Each hub invocation updates its own `tires[t].spinOmega`, while rear-left/right invocations read the counterpart's `spinOmega` during the same dispatch. There is no dispatch-wide barrier, so the result can depend on scheduling. Split into immutable input and output tire buffers, or use separate dispatches with explicit barriers.
2. **Unvalidated CSR indices.** `edgeOffsets[idx]`, `edgeOffsets[idx+1]`, and `edges[e].neighborIdx` are trusted. The host must validate monotonic offsets, final edge count, and every neighbour index before dispatch.
3. **Unvalidated tire and anti-roll indices.** Hub/chassis node references and rear LSD tire indices need host-side range and ownership checks before GPU execution.
4. **Non-finite inputs can poison state.** NaN inverse mass bypasses the `invMass <= 0` pinned check; invalid quaternion, dt, stiffness, damping, relaxation length, inertia or tire coefficients can propagate NaN/Inf. Add finite/range validation and a deterministic safe fallback.
5. **XPBD compliance scaling.** `edge.compliance / (u_dt*u_dt)` requires a strictly positive finite dt and bounded compliance; the current shader assumes this.
6. **Integration rate is not an accuracy guarantee.** A nominal 12 kHz shader step does not establish stability, deterministic results, or 120 Hz gameplay equivalence. Keep the approved 120 Hz gameplay clock and treat substeps as an internal solver detail.
7. **Ground/contact simplification.** A single ground-height plane is not a general road surface, terrain, curb, bank, ramp or multi-contact collision solution.

## Required recovery plan

1. Extract the README shader into a dedicated, versioned source file only after preserving the original source hash and license/provenance.
2. Define a CPU reference model for a single wheel, axle, suspension pair and complete vehicle.
3. Split tire state into read-only input and write-only output; make LSD coupling a deterministic second pass.
4. Validate CSR topology and all indices before dispatch; reject malformed buffers without partial state writes.
5. Add CPU tests for spring-damper energy behaviour, anti-roll symmetry, Pacejka sign/saturation, combined-slip friction ellipse, relaxation ODE convergence, brake/drive torque signs, LSD equalisation and quaternion normalisation.
6. Add seeded scale/edge tests and long-duration stability tests; compare CPU and GPU with documented tolerances.
7. Only then add optional compute backend dispatch and a CPU fallback adapter. Do not wire to the application or protected build files in this recovery pass.

## Acceptance gates

- C++20 CPU reference tests pass under MSVC `/W4 /WX`.
- Shader compiles with the selected supported compiler and target profile.
- No out-of-range GPU buffer access under validation.
- Deterministic CPU reference results across repeated runs.
- GPU comparison reports max absolute and relative error, including edge cases.
- 120 Hz gameplay replay parity and rollback tests pass.
- No claim of AAA Racing integration until runtime, editor selection, save/load and export tests pass.

## Scope and privacy

This report adds no runtime code, model weights, user data, or external assets. It does not modify `main`, root/WindowsNext CMake, CI, Editor or AppShell. Work is isolated on `codex/vehicle-physics-recovery-audit-20261226`.

## Recovery snapshot and CPU reference added

- Extracted the embedded vehicle compute shader verbatim to
  `integrations/physics/vehicle/vehicle_physics_recovered_legacy.comp`.
  Original README source commit: `dabbd837e0304ce19628c711a0babcb6290cfc9e`.
- Added a standalone, dependency-free CPU reference header:
  `integrations/physics/vehicle/vehicle_reference.hpp`.
- Added `vehicle_reference_test.cpp` covering Pacejka odd symmetry and peak
  bounds, combined-slip friction-circle limits, exact transient relaxation
  (including very small dt and zero speed), spring/damper signs, and invalid
  input rejection.
- Added `run_vehicle_reference_tests.ps1` for strict MSVC C++17/C++20
  `/W4 /WX` compilation and execution.
- Local verification performed with GCC C++17 and C++20:
  `-O2 -Wall -Wextra -Werror -pedantic`; both compiled and passed.

This CPU reference is an equation-level oracle, not a complete vehicle
simulation. It does not yet model suspension geometry, chassis integration,
wheel angular state, LSD torque coupling, terrain contacts or full vehicle
handling. The recovered GLSL remains quarantined as legacy source until the
race, bounds and finite-input issues are fixed and shader validation passes.

## Follow-up: deterministic CPU viscous-LSD reference

The standalone CPU reference now includes `step_viscous_lsd`, an exact exponential
relaxation for two wheel angular velocities:

- Conserves axle angular momentum for unequal wheel inertias.
- Monotonically reduces relative wheel speed without explicit-Euler overshoot.
- Rejects invalid inertia, locking coefficient, timestep and non-finite state
  transactionally (input state is unchanged on rejection).
- Uses an immutable pair snapshot and commits both wheel speeds together.

The test suite includes a closed-form unequal-inertia example, very-large-step
convergence, equal-speed and zero-lock no-op cases, invalid-input preservation,
and 10,000 seeded randomized conservation/no-crossing checks.

Strict local GCC C++17 and C++20 runs passed after correcting a sign error caught
by the first test execution. This validates the CPU reference helper only; it
does not repair the legacy GLSL same-dispatch race or prove GPU parity.

## Additional CPU reference work — 2026-12-26

- Added `step_viscous_lsd`: an exact exponential relaxation of the two-wheel relative angular speed for a viscous coupling, with equal-and-opposite internal torque and angular-momentum conservation. It supports unequal wheel inertias, rejects invalid inputs transactionally, and avoids explicit-Euler overshoot.
- Added `anti_roll_pair`: a scalar axle-axis spring/damper reference returning equal-and-opposite left/right forces. It is a reduced reference model, not yet a full 3D suspension geometry solver.
- Expanded seeded tests for LSD conservation, convergence, no-crossing, invalid inputs, and anti-roll force symmetry.
- Corrected an inverted wheel-order assertion in the LSD regression test. The faster left wheel must remain faster during finite-time convergence, while the speed difference decays toward zero.
- The standalone MSVC runner is included at `integrations/physics/vehicle/run_vehicle_reference_tests.ps1`. It has not yet been executed on the user's physical Windows machine; GCC-only local evidence must not be described as MSVC verification.
- The recovered GLSL shader remains unchanged and quarantined. In particular, its shared in-place `tires[]` writes and same-dispatch LSD reads remain unsafe. Do not enable it for runtime use.

## Four-corner suspension reference — 2026-12-26

- Added a reduced four-corner vertical suspension reference with FL/FR/RL/RR spring-damper forces and independent front/rear anti-roll pairs.
- Compression and compression-rate are positive inputs; positive output force acts upward on the chassis.
- The evaluator computes into a temporary output and only commits when all four suspension parameters, both anti-roll parameter sets and all inputs produce finite results.
- Tests cover symmetric bump, left/right roll response, swapped-side symmetry, equal/opposite anti-roll cancellation and invalid-input transactional behaviour.
- This is a reduced scalar vertical model. It is not a full 3D suspension geometry, chassis rigid-body, tyre contact, road surface or vehicle runtime implementation.
- The repository's WindowsNext fast-build workflow does not include this standalone `integrations/physics/vehicle` suite. The dedicated MSVC runner remains the required Windows check. No MSVC result is claimed until that runner is executed.

## Wheel rotation and braking reference — 2026-12-26

- Added `step_wheel_rotation`, a transactional wheel-spin reference using drive torque, differential torque, tire reaction torque, wheel inertia and timestep.
- Brake torque opposes the post-drive wheel speed and clamps at zero, avoiding a numerical sign reversal when a brake impulse exceeds the remaining wheel angular momentum.
- Regression tests cover positive drive, tire reaction opposing drive, forward wheel stopping without reversal, reverse wheel braking, and invalid inertia/brake inputs with unchanged output.
- This is a single-wheel rotational substep reference. It does not yet model brake temperature/fade, ABS, traction control, torque vectoring, wheel-ground contact coupling or a complete drivetrain.
- The latest wheel-rotation additions have not yet been run through the standalone GCC/MSVC test suite. Do not count them as passed until the combined test executable succeeds under strict C++17/C++20 and MSVC on Windows.

## Quasi-static chassis load transfer — 2026-12-26

- Added `estimate_wheel_normal_loads` for longitudinal pitch load transfer and lateral roll load transfer split between front and rear axles by a configured front roll-stiffness fraction.
- Sign convention: positive longitudinal acceleration transfers load rearward; positive lateral acceleration transfers load to left/outside wheels.
- Loads are clamped at zero and `wheel_lift` is reported when the raw quasi-static calculation unloads a wheel. In that case, total normal load is not conserved by this reduced model; dynamic chassis/contact simulation is required.
- Tests cover static equal distribution, longitudinal transfer, lateral transfer direction, left/right symmetry, wheel-lift detection and transactional rejection of invalid track width.
- This remains a quasi-static reference, not a coupled 6-DOF chassis, suspension kinematics, aero, tire-contact or transient load-transfer solver.
- The combined standalone suite including the newest load-transfer tests has not yet been executed. Run `run_vehicle_reference_tests.ps1` on Windows for strict MSVC C++17/C++20 verification. Do not infer this test from the WindowsNext application fast-build workflow.

## FWD/RWD/AWD torque distribution reference — 2026-12-26

- Added validated open-differential baseline torque routing for front-wheel drive, rear-wheel drive and all-wheel drive.
- AWD front/rear axle fraction is explicit; left/right split fractions are explicit per axle. The two wheel torques are computed by subtraction from axle torque to minimise split-rounding drift.
- Positive drive torque and negative engine-braking torque are both supported; total wheel torque must equal input torque within floating-point tolerance.
- Invalid layout, non-finite torque or ratios outside [0,1] are rejected transactionally.
- Regression cases cover FWD, RWD, 35:65 AWD, asymmetric left/right splits, negative torque conservation and invalid inputs.
- This is torque distribution only. It is not a transmission/gearbox, clutch, engine map, centre differential dynamics, traction control, torque vectoring or full drivetrain integration.
- The complete combined reference suite (including the newest drivetrain additions) has not yet been executed. The supplied standalone MSVC C++17/C++20 runner must be run on the user's Windows PC; do not count the application fast-build workflow as proof of this independent suite.

## ABS and traction-control reference — 2026-12-26

- Added a stateless, deterministic supervisory limiter that calculates signed longitudinal slip and scales requested brake torque (ABS) and drive torque (traction control) using configurable start/full intervention thresholds.
- Slip is direction-aware for forward and reverse travel; reference speed is bounded away from zero to avoid division instability at low speed.
- Output scales are clamped to [0, 1]. The function validates all parameters and commits output only after successful finite calculations.
- Regression tests cover free rolling, ABS intervention, traction intervention, full intervention, reverse-direction braking/drive, and invalid-parameter transactional rejection.
- This is a supervisory torque limiter only. It does not implement wheel-speed sensor filtering, hydraulic pressure dynamics, ABS pulsing, yaw stability control, per-wheel brake hydraulics or a closed-loop vehicle controller.
- The combined reference suite including ABS/TCS, four-corner suspension, wheel rotation and load-transfer tests remains unexecuted on the target PC. Run `run_vehicle_reference_tests.ps1` for strict MSVC C++17/C++20 verification.

## FWD/RWD/AWD baseline drivetrain split — 2026-12-26

- Added a deterministic baseline torque distributor for front-wheel drive, rear-wheel drive and all-wheel drive.
- FWD sends all efficiency-adjusted engine torque to the front axle; RWD sends it to the rear axle; AWD uses a validated configurable front-axle share.
- The baseline splits each driven axle equally left/right, representing an open differential. The existing viscous-LSD reference remains a separate subsequent axle correction; this function does not yet combine LSD or torque vectoring.
- Positive and negative engine torque are preserved, allowing the caller to represent drive or engine-braking/regen conventions.
- Regression tests cover all three layouts, efficiency, torque conservation, negative torque and transactional rejection of invalid split/efficiency values.
- This is a torque allocation reference, not a full gearbox, clutch, transfer case, centre differential, axle differential or traction-aware torque-vectoring model.
- The combined standalone suite including FWD/RWD/AWD tests still requires execution using the supplied strict MSVC C++17/C++20 runner on Windows.

## Center differential and drivetrain deduplication — 2026-12-26

- Re-audited the branch and found an earlier FWD/RWD/AWD distributor, `distribute_drive_torque`, already supported independent front-axle and left/right axle splits. Removed the later duplicate drivetrain API and its duplicate tests; the original richer API is retained as the single source of truth.
- Added `apply_center_differential`: a bounded viscous center-coupling torque correction based on front/rear mean wheel-speed difference. The correction is equal and opposite at the axles, so the sum of axle torque deltas is zero.
- The coefficient is interpreted as torque per angular-speed difference; no timestep multiplier is applied because the output is torque, not angular impulse. A configured maximum transfer torque clamps the correction.
- Tests cover direction of transfer toward the slower axle, torque conservation, max-transfer clamp, equal-speed and zero-lock no-op, and transactional rejection of invalid coefficients.
- The center coupling is a simple viscous reference, not a mechanical planetary center differential, locking clutch thermal model or traction-aware torque allocator.
- Latest combined source/test suite has not yet been executed. Standalone MSVC C++17/C++20 runner remains required; the application fast-build workflow does not compile this isolated reference suite.

## Four-wheel traction-capacity allocator — 2026-12-26

- Added a deterministic weighted water-filling allocator with per-wheel capacity `mu * normal_load * wheel_radius`.
- It respects per-wheel preferred shares, caps each wheel at its available friction capacity, preserves the sign of positive/negative requested torque, and reports both delivered and unmet torque.
- Saturation decisions use a snapshot of the remaining demand so wheel iteration order cannot change the allocation. A small scale-aware floating residual is clamped after saturation passes.
- Added deterministic seeded 10,000-case checks for capacity bounds, delivered-plus-unmet conservation, and maximum feasible delivery.
- A standalone local GCC C++17/C++20 strict harness for the allocator passed both standards, including the 10,000 seeded cases. This harness mirrors the allocator logic; it is not execution of the entire repository test file or MSVC.
- The allocator is a torque-capacity reference. It does not itself compute tire forces, wheel angular acceleration, differential torque, yaw moment or ABS/TCS feedback; those systems must be coupled in a later vehicle step.

## Traction-bounded axle torque vectoring — 2026-12-26

- Added `apply_axle_torque_vectoring`, which shifts torque between left/right wheels while preserving the axle torque sum.
- Each wheel is constrained by `abs(Twheel) <= mu * normal_load * wheel_radius`; requested delta is additionally bounded by a configured maximum.
- Reports applied and unmet left-wheel delta and computes yaw moment using `Mz = track_width/(2*wheel_radius) * (T_right - T_left)` under the documented coordinate convention.
- The solver fails closed if the existing axle torque state makes the traction constraints infeasible; it does not silently create or delete torque to satisfy impossible limits.
- Regression tests cover yaw sign, axle torque conservation, asymmetric wheel grip saturation, unmet vectoring, invalid geometry, and infeasible pre-existing wheel torque.
- An isolated strict GCC C++17/C++20 harness covering nominal, saturation, reverse-direction delta, conservation, per-wheel capacities and 100,000 seeded feasible cases passed both compile and execution. This harness is separate from the complete repository test source; the full suite and MSVC still require verification.
- This is a per-axle torque-vectoring reference, not a closed-loop yaw controller. It needs vehicle-state feedback, steering/yaw targets, stability limits, and coordination with ABS/TCS before runtime use.

## Calibrated engine torque map — 2026-12-26

- Added a piecewise-linear engine torque map over caller-supplied RPM/torque samples; no synthetic vehicle-specific engine curve is assumed.
- Validates strictly increasing RPM samples, finite non-negative torque, idle/redline/rev-limit ordering, positive gear/final-drive ratios, efficiency in [0,1], and throttle in [0,1].
- Converts wheel angular speed to engine RPM through gear and final-drive ratio, interpolates engine torque, applies throttle and driveline efficiency, and returns axle torque.
- Above the rev limit, torque is cut and a limiter flag is set. Below idle or above the configured redline, positive engine torque is zero.
- Tests cover interpolation, gear multiplication, efficiency, throttle scaling, rev-limit cut, below-idle behaviour, malformed curve rejection and invalid throttle transactionality.
- This is an engine-map/ratio reference, not a full gearbox, clutch, torque-converter, shift scheduler, engine inertia, turbo transient or engine-braking model.
- The combined reference test suite including this engine-map addition has not yet been executed. The standalone MSVC C++17/C++20 runner remains the required Windows check.

## Per-wheel ABS / traction supervisory reference — 2026-12-26

- Added `step_wheel_assist` with explicit slip convention: positive longitudinal slip means driven-wheel spin; negative slip means braking lock.
- ABS and traction control use separate entry thresholds, hysteresis bands, modulation ranges and active flags. The output scales are bounded to [minimum_scale, 1].
- ABS scales requested brake torque when lock slip is detected; traction control scales requested drive torque when wheelspin is detected. With no corresponding requested torque, that controller resets to unity.
- State updates are transactional: invalid parameters, slip or prior state reject without mutation.
- Tests cover entry, hysteresis hold, recovery, independent ABS/TCS operation, no-torque reset, scale bounds and invalid-input rejection.
- This is a per-wheel supervisory slip controller only. It is not a full hydraulic ABS pressure model, wheel-speed sensor/filter, brake pressure dynamics, vehicle yaw stability controller, or closed-loop four-wheel vehicle integration.
- The combined standalone suite including this addition has not yet been executed. Run the provided strict MSVC C++17/C++20 script on Windows before treating it as verified.

## Torque vectoring and engine-map oracle correction — 2026-12-26

- Added `split_axle_torque_for_yaw`: a bounded left/right axle torque split that maps requested yaw moment to a wheel-torque difference, preserves total axle torque, enforces per-wheel torque limits and reports achieved yaw plus saturation.
- Tests cover positive/negative yaw direction, axle torque conservation, saturation and transactional rejection.
- During test review, found the engine-map interpolation test oracle used the wrong linear segment for its 5,019 RPM sample. Corrected the expected value to interpolate the 3,000–6,000 RPM segment. This was a test defect, not an engine-map implementation change.
- The complete combined suite still needs execution after the latest additions; earlier GCC results do not certify the current combined suite. MSVC C++17/C++20 and target PC verification remain outstanding.

## Closed-loop yaw-rate supervisory reference — 2026-12-26

- Added `compute_yaw_stability_request`, a bounded yaw-rate supervisory controller using the kinematic bicycle target (r_des = v tan(delta)/L), proportional yaw-rate error and derivative yaw-acceleration damping.
- The controller outputs a bounded corrective yaw moment and its equivalent left-wheel torque shift, using the same sign convention as `apply_axle_torque_vectoring`. The caller must pass that request through the traction-bounded axle vectoring stage; no direct actuation bypass is added.
- Reverse travel reverses the desired yaw rate for the same steering angle. Steering and yaw rate are bounded, and invalid geometry/gains are rejected transactionally.
- Tests cover forward/reverse target direction, moment saturation, torque-shift sign, disabled mode and invalid-geometry rejection.
- This is a supervisory reference, not a validated ESC/ESP system. It has no vehicle yaw inertia model, sideslip estimator, tire-force observer, steering actuator dynamics, brake-by-wire controller or closed-loop vehicle validation.
- The latest combined reference suite has not yet been executed after yaw-control additions. The strict MSVC C++17/C++20 runner remains the Windows acceptance step.

## Traction allocator zero-preference correction — 2026-12-26

- Code review found that the allocator counted capacity on wheels whose preferred share was exactly zero. If all positive-share wheels saturated while zero-share wheels still had capacity, the remaining demand could reach a zero active-weight set and fail.
- Corrected the allocation domain: only wheels with strictly positive preferred share contribute to allocatable capacity or participate in weighted water-filling. Zero-share wheels receive exactly zero torque by design; demand beyond the preferred wheels' combined capacity is reported as unmet rather than silently re-routed against policy.
- Added a regression with four available wheels but a preference vector of [1,0,0,0]; only the first wheel is used, its capacity is respected, and the remainder is reported unmet.
- This is a policy-preserving fix, not a fallback-to-all-wheels strategy. Callers that want fallback redistribution must provide positive preference weights for those wheels.

## Heightfield terrain sampling reference — 2026-12-26

- Added allocation-free bilinear heightfield sampling over caller-owned row-major height data, with explicit dimensions, origin and positive X/Z spacing.
- Returns interpolated height plus an analytic normalized surface normal derived from bilinear cell gradients.
- Accepts exact outer grid edges; rejects coordinates outside the finite grid, null storage, invalid dimensions/spacing, non-finite coordinates and non-finite corner samples. Output is transactional.
- Tests cover a known planar slope with analytically expected normal, interpolation at a cell centre, the final grid corner, out-of-bounds rejection, invalid spacing, null storage and NaN sample rejection.
- This is a heightfield sampling primitive only. It does not yet implement wheel ray/sweep contact, suspension travel constraints, frictional contact impulses, triangle-mesh collision, deformable terrain or asynchronous streaming.
- The combined standalone vehicle reference suite has not yet been run after recent yaw control, traction allocation and terrain sampling additions. Strict MSVC C++17/C++20 execution on Windows remains outstanding.

## Heightfield wheel-contact reference — 2026-12-26

- Added a wheel-vs-heightfield vertical contact evaluator using sampled terrain height and analytic terrain normal.
- Computes wheel-bottom penetration from centre height and radius; when penetrating, calculates a non-negative spring/damper normal load. Airborne wheels return a valid no-contact, zero-load result.
- Validates wheel geometry, stiffness/damping and all kinematic inputs; output is committed only after finite calculations.
- Tests cover known penetration/load, terrain-normal propagation, airborne/no-load behaviour, negative damping-load clamping and invalid-radius transactional rejection.
- This is a reduced vertical contact reference. It is not a full wheel raycast/sweep, tire patch, friction impulse, suspension arm geometry or rigid-body contact solver.

## Traction-limited yaw actuation composition — 2026-12-26

- Added `compute_traction_limited_yaw_actuation`, composing the bounded yaw-rate supervisory controller with the axle torque-vectoring stage.
- The controller's requested yaw correction is converted to a requested left/right torque shift, then constrained against each wheel's `mu * normal_load * radius` capacity and the configured transfer limit.
- Output distinguishes requested yaw moment, actually achieved yaw moment and unmet yaw moment. It does not claim the requested correction was achieved when tire grip is insufficient.
- Regression covers high yaw error with unequal wheel normal loads, torque-sum conservation, per-wheel traction limits, positive but reduced achieved yaw correction, unmet moment reporting and transactional invalid-load rejection.
- This is a feed-forward/supervisory composition reference; no closed-loop vehicle integration, actuator timing, tire combined-force coupling or stability certification is claimed.

## Terrain-aligned combined tire force — 2026-12-26

- Added `resolve_terrain_tire_force`: projects vehicle-forward onto the sampled terrain tangent plane, constructs an orthonormal lateral direction and converts requested longitudinal/lateral tire forces into world-space force.
- Combined tangential force is clamped to the friction circle `hypot(F_long,F_lat) <= mu * normal_load`; the achieved scale is returned.
- Invalid/non-finite basis vectors, parallel forward/normal vectors, negative load or friction and non-finite results are rejected transactionally.
- Added flat-ground and sloped-ground checks, tangent-plane orthogonality, friction-circle saturation, zero-grip behaviour and invalid-input rejection.
- The first test draft incorrectly expected zero world-X force even though the requested lateral force lies along the world-X tangent on flat ground. Corrected the assertion to verify both tangent components and total force magnitude. Isolated strict GCC C++17/C++20 harness now compiles and passes.
- This is a force-basis/friction-limit primitive, not a full tire relaxation/contact-patch/combined-slip dynamics model. The full combined repository test suite and MSVC runner remain outstanding.

## 3D chassis contact wrench — 2026-12-26

- Added `compute_contact_wrench`, converting a world-space contact force at a terrain/wheel contact point into chassis force and torque using `tau = (contact - centre_of_mass) cross force`.
- Uses an explicit right-handed cross-product convention and rejects non-finite input or overflowed torque transactionally.
- Tests cover an axis-aligned wheel force with expected pitch moment, zero lever arm, a general non-axis-aligned cross product and non-finite input.
- The first general-vector test had an inverted X-component expectation. Corrected it to `tau_x = r_y F_z - r_z F_y`; isolated strict GCC C++17/C++20 tests now pass.
- This computes a contact wrench only; it does not integrate a 6-DOF chassis or resolve contact impulses.

## Contact wrench and reduced chassis 6-DOF reference — 2026-12-26

- Added `compute_contact_wrench`, which maps a contact force and world-space lever arm into force plus torque using the right-handed cross product `tau = r x F`. It rejects non-finite inputs/results transactionally.
- Added `integrate_chassis_rigid_body`, a reduced semi-implicit 6-DOF chassis reference integrating world-space linear force/gravity, diagonal world-frame inertia torque, angular velocity and a normalised quaternion.
- Explicit model limitation: inertia is treated as diagonal in the world frame; rotating-body inertia tensor transformation and gyroscopic coupling are not implemented. This is a testable reduced reference, not a production rigid-body solver.
- Timestep is constrained to (0, 0.05] seconds. Invalid mass/inertia/orientation, non-finite state and overflow reject the step without mutating state.
- Regression tests cover contact cross-product signs, vertical force at a lever arm, general 3D wrench, linear acceleration/displacement, angular acceleration, quaternion normalisation, gravity, invalid timestep, zero inertia and degenerate quaternion.
- The previous isolated contact-wrench harness initially failed due to an inverted expected torque-X sign; the expected sign was corrected and the isolated GCC C++17/C++20 harness passed. The newly added combined repository tests for contact wrench and 6-DOF integration have not yet been run under the complete suite or MSVC.

## Chassis rigid-body upgrade — 2026-12-26

- Upgraded `integrate_chassis_rigid_body` from a world-diagonal angular approximation to diagonal BODY-frame inertia with body-frame angular velocity.
- World-space contact torque is rotated into body coordinates using the normalized orientation quaternion.
- Angular acceleration includes the gyroscopic term `omega x (I * omega)`; updated body angular velocity is rotated back to world space for quaternion integration.
- Quaternion is normalized after every accepted step. State update remains transactional with finite/range checks and dt in (0, 0.05].
- Products of inertia and a full non-diagonal inertia tensor are still not represented. This is a reduced rigid-body reference, not a production constraint solver.
- Added tests for gyroscopic coupling under nonzero body angular velocity and world-to-body torque transformation with a 90-degree chassis yaw.
- Strict isolated GCC C++17/C++20 tests for contact wrench and the earlier reduced chassis step passed; the latest body-frame/gyroscopic upgrade and combined suite have not yet been run end-to-end. MSVC and physical AMD validation remain outstanding.

- During review, recalculated the gyroscopic regression from `omega x (I*omega)` and corrected the expected Z angular-velocity increment from -0.015 to -0.005 rad/s for the chosen state and 10 ms step. The corrected expected value follows the cross product `(1,2,0) x (2,6,0) = (0,0,2)`.

- A standalone strict GCC harness mirroring the current body-frame chassis integration and contact-wrench equations passed under C++17 and C++20 after checking the gyroscopic value and rotated world/body torque mapping. This harness is not the full repository test executable and does not substitute for MSVC verification.

## Full symmetric inertia tensor — 2026-12-26

- Extended `ChassisRigidBodyParameters` with body-frame products of inertia `Ixy`, `Ixz`, `Iyz`; existing diagonal fields remain source-compatible.
- Chassis angular momentum is now the full symmetric matrix product `L = I * omega`; gyroscopic torque remains `omega x L`.
- Angular acceleration uses the analytic inverse of the symmetric 3x3 inertia tensor. Positive-definiteness is checked using Sylvester's criterion (first leading principal minor and determinant) before any state mutation.
- Added tests for off-diagonal gyroscopic coupling, cross-axis acceleration from body-Y torque, non-positive-definite rejection, and rotated world/body torque mapping. Updated the rotated-torque expectation because off-diagonal inertia correctly couples a body-Y torque into body-X acceleration.
- A separate strict GCC harness mirroring the current full-tensor equations passed C++17 and C++20, including 100,000 seeded positive-definite tensor cases with finite, normalized quaternion checks. This is not the full repository suite or MSVC verification.
- Remaining limitations: inertia tensor is constant in body coordinates; no changing mass distribution, suspension-derived inertia, constraint impulses, or coupled tire/chassis solve. Full Windows/MSVC and Radeon verification remain outstanding.
