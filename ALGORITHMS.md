# Game algorithms and formulas

A working reference for MTBStudioX Pro. It lists what to use and why. **A listing here does not mean the feature is built.**

Status marks:
- **[code]** implemented in [`game_formulas.hpp`](WindowsNext/Source/Core/game_formulas.hpp), covered by `game_formulas_test.cpp`
- **[repo]** already has code elsewhere in this repository
- **[ref]** reference only, as far as this document is concerned (other code may exist that was not audited)

Units are SI. `dt` is the fixed time step.

## 1. Simulation core

| Topic | Formula / method | Notes | Status |
|---|---|---|---|
| Fixed time step | `acc += frame; while (acc >= h) { step(h); acc -= h; }`, render with `alpha = acc / h` | Clamp `frame` to avoid a spiral of death | [ref] |
| Semi-implicit Euler | `v += a*h; x += v*h` | Stable and cheap; default for gameplay | [ref] |
| Collision impulse | `j = -(1+e)(v_rel . n) / (1/mA + 1/mB)` | No friction or rotation in this form | [code] |
| XPBD constraint | `dL = (-C - a~L) / (sum w|grad C|^2 + a~)`, `a~ = a/h^2` | Joints, cloth, ragdolls | [ref] |
| Broad phase | Sweep and prune, spatial hash, dynamic AABB tree | Pick by object count and motion | [ref] |

## 2. Movement by genre

| Genre | Formula / method | Status |
|---|---|---|
| Platformer jump design | `g = 2H/T^2`, `v0 = 2H/T` for apex height H at time T | [code] |
| Platformer feel | Coyote time, jump buffer, dash | [repo] `platformer_motion.hpp` |
| Smoothing (any) | `x = target + (x - target) * exp(-rate*dt)` | [code] |
| Camera, aim sway | Exact critically damped spring | [code] |
| FPS ground and air | Accelerate along wish direction: `add = clamp(wishSpeed - v.wishDir, 0, accel*wishSpeed*dt)`; friction `v *= max(0, 1 - f*dt)` | [ref] |
| Shooter projectiles | Solve `|p + v t| = s t` for the earliest `t >= 0` | [code] |
| Racing tyres | Pacejka `F = Fz D sin(C atan(Bx - E(Bx - atan Bx)))` | [code] |
| Racing drag and downforce | `F = 0.5 rho Cd A v^2`, same form with `Cl` | [ref] |
| Vehicle steering (low speed) | Bicycle model `yawRate = v tan(delta) / wheelbase` | [ref] |
| Fighting | Frame data (startup, active, recovery), advantage = defender stun minus attacker remaining frames | [ref] |
| Flight | Lift and drag `0.5 rho v^2 S C(alpha)`, stall past critical angle | [ref] |
| Swimming | Buoyancy `rho g V_submerged`, quadratic drag | [ref] |
| Climbing, vaulting | Ledge sweep casts, then IK for hands and feet | [ref] |
| NPC steering | Seek, arrive, pursue, avoid; add ORCA for crowds | [ref] |
| Pathfinding | A* `f = g + h` on grid or navmesh, funnel smoothing | [ref] |

## 3. Ray tracing

| Topic | Method | Status |
|---|---|---|
| Ray / box | Slab test | [code] |
| Ray / triangle | Moller-Trumbore | [code] |
| Acceleration | BVH built with surface area heuristic `C = Ct + Ci (AL NL + AR NR) / A` | [ref] |
| Reflection, refraction | `r = d - 2(d.n)n`, Snell `n1 sin a = n2 sin b` | [ref] |
| Hardware ray tracing | DirectX Raytracing: BLAS per mesh, TLAS per frame, inline queries for shadows | [ref] |

## 4. Path tracing

Rendering equation: `Lo = Le + integral f(wi, wo) Li (n . wi) dwi`

| Topic | Formula / method | Status |
|---|---|---|
| CPU reference tracer | Diffuse spheres, cosine sampling, Russian roulette | [repo] `lsr_path_reference.hpp` |
| Specular BRDF | Cook-Torrance `D G F / (4 (n.v)(n.l))` | [ref] |
| D term | GGX `a^2 / (pi ((n.h)^2 (a^2-1) + 1)^2)` | [code] |
| F term | Schlick `F0 + (1-F0)(1-cos)^5` | [code] |
| G term | Height-correlated Smith | [ref] |
| Light + BSDF sampling | MIS power heuristic | [code] |
| Many lights | Weighted reservoir sampling (the core of ReSTIR; reuse and bias correction still needed) | [code] |
| Noise removal | Temporal accumulation with motion vectors, then SVGF or an AI denoiser | [ref] |
| Output | Linear HDR, exposure, tone map, then display encoding | [ref] |

## 5. Character creation

| Topic | Method | Status |
|---|---|---|
| Body shape | Base mesh plus blend shapes `v = base + sum wi * delta_i` | [ref] |
| Skinning | Linear blend; dual quaternion to reduce candy-wrapper twisting | [ref] |
| Limb IK | Two-bone, law of cosines (add a pole vector for bend direction) | [code] |
| Spines, tails | FABRIK | [ref] |
| Animation selection | Motion matching: lowest weighted distance of pose and future trajectory | [ref] |
| Checks before export | Normalised skin weights, no degenerate triangles, consistent winding | [ref] |

## 6. Stage creation

| Topic | Method | Status |
|---|---|---|
| Terrain | Seeded value noise summed as fractal octaves | [code] |
| Object scatter | Poisson-disk sampling | [ref] |
| Rooms and dungeons | BSP split or room graph, then verify start-to-goal reachability | [ref] |
| Tile layouts | Wave Function Collapse with retry on contradiction | [ref] |
| Pacing | Difficulty curve with rest beats; teach, test, then combine mechanics | [ref] |
| Jump reach check | Flat gap limit is about `runSpeed * 2T` when rise and fall gravity match | [ref] |
| Performance | Frustum and occlusion culling, LOD by screen size, streaming by distance | [ref] |

## 7. Frame budgets

| Target | Budget per frame |
|---|---|
| 30 fps | 33.3 ms |
| 60 fps | 16.7 ms |
| 120 Hz | 8.3 ms |

Measure on the real target machine before claiming a target is met.
