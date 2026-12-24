# RPG and platformer mechanics — reference audit and MTB-native implementation guidance

Date: 2026-12-24  
Target: MTBStudioX Pro / Hybrid Intelligence knowledge library  
Standard: C++20, Project V9, deterministic CPU reference, optional AMD acceleration  
Classification: **mechanic-inspired engineering models**. The numerical coefficients in the supplied game examples are not verified source-game constants. Do not claim binary/gameplay compatibility with the named titles.

## 1. Important timing correction

A 120 Hz MTB simulation is a design choice, not proof that a source game used 120 Hz. Keep three clocks separate:

- **Authoritative simulation:** fixed dt=1/120 s for new MTB-native gameplay.
- **Source compatibility clock:** retain the original game/update cadence when reproducing a source game's discrete behaviour.
- **Rendering:** interpolate between completed simulation states; render FPS must not change physics, damage, AI decisions, timers, resource consumption or deterministic outcomes.

Use an integer tick counter for gameplay timers. Convert seconds to ticks with a documented rounding policy; do not accumulate floating-point wall-clock time for deterministic gameplay events.

## 2. Fable II-inspired combat, charging, economy and alignment

The supplied flourish, five-tier Will charge, rent and two-axis morality/purity equations are useful **prototype design hypotheses**, not verified Lionhead engine formulas.

### Reusable MTB models

- Melee damage pipeline:
  \[
  D=\max(0,\lfloor D_0 M_{style}M_{combo}M_{augment}M_{critical}\rfloor-A_{flat})
  \]
  Apply resistance/armour in a separately named stage. Define whether multipliers stack additively or multiplicatively in the profile data; do not silently mix both.
- Charge tier:
  \[
  L=\min(L_{max},1+\lfloor t_{held}/T_{tier}\rfloor)
  \]
  Clamp charge duration, define whether release occurs before or after the current tick update, and test exact tier boundaries at T_tier-1 tick, T_tier, and T_tier+1.
- Rent/economy: schedule payments as discrete calendar events. Store elapsed ticks and property state; specify pause/offline behaviour, ownership changes, rounding and negative-rent policy. Never assume every title uses a five-minute real-time interval.
- Morality and purity should be separate bounded integer/fixed-point axes with explicit event deltas and clamping. A rent setting can influence purity only if that rule is enabled by the selected game profile.

### Corrections to the supplied sample

- HeroFable2 morality is not updated by the sample; only purity changes at rent payout.
- Validate/clamp star_rating to its declared range and rent_slider to [-1, 1] before calculating payouts.
- Use checked/saturating currency addition to prevent int64_t overflow.
- The sample's 0.65 s charge tier and damage multipliers are tunable assumptions, not established Fable II constants.
- Separate input edge events (pressed/released) from held state so a single button press cannot accidentally retrigger attacks or spell release.

## 3. Witcher 3-inspired RPG damage, toxicity and shields

The supplied Euphoria expression
\[
M=1+\min(0.75,0.0075\tau)
\]
is a candidate balance curve only. It must not be labelled as the game's exact patch-4.0 formula without a pinned source or reproducible in-game test.

For an MTB RPG, use a data-driven status pipeline:

1. Validate toxicity and active-effect caps.
2. Resolve mutation/perk modifiers for the selected build.
3. Compute base attack or sign power.
4. Apply critical, armour, resistance and minimum-damage rules in a documented order.
5. Update shield/health and status timers using fixed ticks.

Do not assume every adrenaline point gives a universal +10% multiplier. Perks, mutations, difficulty and patch versions may change the interaction. Quen capacity should be a profile-configured shield rule with explicit overflow and break behaviour, not inferred from one generic formula.

## 4. Kingdoms of Amalur-inspired combo, fate and time dilation

A combo multiplier such as 1+0.05*min(k,10) is a useful tunable curve, not a verified universal Reckoning damage rule.

For deterministic time dilation, use a separate accumulator per simulation domain:
\[
A_{enemy}\mathrel{+}=s_{enemy}dt,\qquad A_{player}\mathrel{+}=s_{player}dt
\]
Advance each domain only when its accumulator reaches its own fixed step. Keep input sampling, UI, audio and network clocks outside the slowed enemy clock. Define whether projectiles, hazards, status effects and boss timers belong to the player, enemy or world time domain. This prevents a global slow-motion multiplier from unintentionally slowing everything.

Fate drain and Fateshift rewards should be explicit state transitions with bounds and cancellation rules. The supplied 1.5–2.0 XP multiplier is illustrative and must be calibrated against the chosen game design.

## 5. Dragon's Dogma 2-inspired loss gauge and knockdown

A maximum-health loss gauge is well modelled as a separate cap:
\[
H_{cap}'=\max(H_{floor},H_{cap}-\alpha D_{taken}),\qquad
H'=\min(H_{cap}',\max(0,H-D_{taken}))
\]
The coefficient alpha, floor, recovery events and damage categories are game/profile data; the supplied 0.35 is not source-verified.

Knockdown should be a bounded accumulation system:
\[
K'=\max(0,K-r_{recover}dt)+K_{impact}
\]
Trigger stagger/topple using per-enemy thresholds and cooldown/state gates. Apply weak-point multipliers only while the enemy is in the corresponding vulnerable state. Encumbrance should affect movement/stamina through explicit weight bands or a measured continuous curve, with monotonicity and boundary tests.

## 6. Oddworld and Ori — platforming, stealth, Bash and environmental simulation

The repository already contains oddworld_mechanics_120hz.* and ori_wotw_120hz.*. Keep those as reference candidates, but do not treat their supplied pixel sizes, noise amplitudes, Quarma thresholds, gravity constants, fire coefficients or ability speeds as verified title-specific constants.

### Reusable platformer movement

Use semi-implicit integration for a deterministic baseline:
\[
v_{n+1}=\operatorname{clamp}(v_n+a_n dt,-v_{term},v_{max}),\quad
x_{n+1}=x_n+v_{n+1}dt
\]
Use distinct rising, apex and falling gravity only where the profile calls for it. Test jump apex, airtime, early-release cut, landing, slopes, moving platforms and variable frame-rate rendering.

### Bash / impulse conservation

Do not assign equal-and-opposite **velocities** to objects of different mass. Apply an impulse:
\[
v_{player}'=v_{player}+J/m_{player},\qquad
v_{target}'=v_{target}-J/m_{target}
\]
Clamp the impulse, validate masses, and decide whether the target is movable, anchored or kinematic. Reset air abilities through explicit ability-state transitions, not incidental movement code.

### Stealth and acoustic propagation

Use an explicit noise event with source strength, material/occlusion attenuation and distance falloff. A simple inverse-distance heuristic can be a low-cost fallback, but it is not a verified A.L.I.V.E. detection formula. Separate hearing, line-of-sight, suspicion, alert and combat states; test sneak/walk/run/roll and occluder boundaries.

### Fire and Quarma

A heat-diffusion model is an MTB environmental simulation, not proof of the source game's fire solver. Use a stable discretization (or bounded explicit timestep), non-negative fuel/wetness, ignition/extinguish hysteresis and conservation/bounds tests. Avoid updating a cell's burning state in-place while neighbouring cells are being evaluated; compute next-state arrays then commit them.

Quarma should be computed from actual saved/lost/dead/remaining counts and each level's explicit rule table. Do not reuse one global Q>=0.5 or Q>=0.8 threshold across Oddworld titles or endings without source verification.

## 7. Mandatory validation and knowledge-retention rules

For every formula/code sample imported from game research, record:

- source title, platform, patch/version and source URL or controlled-test reference;
- classification: source-verified, experimentally measured, derived approximation, or illustrative assumption;
- units, update cadence, rounding order, integration method and state ownership;
- known limits, counterexamples and confidence;
- licence/provenance status for any executable source code.

Required automated tests include finite-input validation, overflow/bounds, exact timer boundaries, deterministic replay hashes, 30/60/120 Hz render independence, low/high frame-rate parity, status-effect expiry, simultaneous events, cancellation and rollback.

Keep useful formulas and failure explanations in the reference library even if an executable prototype is retired. Do not promote a reference formula into production gameplay until it passes workload-specific benchmarks, regression tests, compatibility checks and human approval. Do not auto-delete or auto-replace production algorithms.
