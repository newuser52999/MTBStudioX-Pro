# Character runtime

The existing CMake project in `patch39` builds creature rigs, the character library in
`patch38` and its procedural terrain and humanoid rig dependency. For the character
library alone, configure `patch38` and link `mtb_character_generation`. Its public
headers require C++20. Set `BUILD_TESTING=OFF` for a library-only build.

## Windows verification

Run from the repository root in a Visual Studio 2022 environment.

```powershell
cmake -S packages/character_generation/patch39 -B build-character -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build build-character --config Release --parallel
ctest --test-dir build-character -C Release --output-on-failure --no-tests=error
```

The character workflow uses these commands. MSVC builds the libraries and test
executables with `/W4 /WX /permissive-`. The same CMake projects support GCC with
warnings treated as errors.

## Pose evaluation

- `skeleton_pose.hpp` defines the world transform and the parent-first evaluator.
  `skeletal_pose.hpp` forwards to it. The generated-rig overload converts absolute
  bind positions and local Euler channels into relative transforms. The generic
  overload accepts local translations, unit quaternions and positive scales.
- `two_bone_ik.hpp` takes two lengths, a root, a target and a bend pole.
  `rig_chain_ik.hpp` derives the lengths from three pose positions and calls the
  same solver. Check `target_clamped` and `end_effector_error` for reach limits.
- `terrain_leg_ik.hpp` combines generated-rig FK, bilinear height sampling,
  leg IK and skinning transforms in `evaluate_terrain_pose`. Pass one
  `FootPlant` per planted foot. Set its joint index to the foot beneath the ankle,
  knee and hip. Supply the desired sole X/Z and knee pole in terrain coordinates
  with Y up. The generated humanoid uses `recipe.leg_length * 0.12` for the
  pivot-to-sole distance. Clearance is vertical. Swinging feet follow the input
  animation, so omit them from the contact list.
- A failed contact leaves the previous output intact. A successful pose supplies
  `world` for joints and `skinning` for `evaluate_character_deformation` and
  `AnimationPoseSample::joints`. The application controls motion, contact timing
  and recovery when the root is too far from a contact.

[The terrain regression](patch38/tests/terrain_leg_ik_tests.cpp) exercises the
complete CPU path, including two planted feet on a slope, a moving root,
a released leg and unreachable targets. The Windows editor has its own
persistence and rendering code. This package does not change editor playback.

## Walking and running

`sample_locomotion` drives the generated humanoid along a straight track on a
heightfield. Keep the track settings fixed while advancing elapsed seconds.
Sampling the same time reproduces the same frame, even after seeking backwards.

```cpp
#include "mtbx/character/locomotion.hpp"

bool sample_run(const mtbx::procgen::CharacterRig& rig,
                const mtbx::procgen::Terrain& terrain, double seconds,
                mtbx::character::LocomotionFrame& frame) {
    mtbx::character::LocomotionSettings settings;
    settings.gait = mtbx::character::Gait::Run;
    settings.start_x = 4.0;
    settings.start_z = 4.0;
    settings.heading_degrees = 0.0;
    return mtbx::character::sample_locomotion(rig, terrain, settings, seconds, frame);
}
```

Use `Gait::Walk` for walking. The default rig has 0.92 m legs. At the default
playback rate the two cycles have the following timing.

| Gait | Full stride | Speed | Stance per foot | Support |
| --- | ---: | ---: | ---: | --- |
| Walk | 1.00 s | 1.10 m/s | 60% | One or both feet |
| Run | 0.70 s | 2.56 m/s | 36% | One foot or flight |

Stride length scales with leg length. A positive `playback_rate` scales both
speed and cadence. Heading is in degrees from +Z toward +X. Start far enough
inside the grid to cover both feet, including each swing's previous and next
contact. Time zero is left touchdown.

- Read `frame.feet[0]` for the left foot and `frame.feet[1]` for the right.
  Each gives the contact flag, joint index, world sole position and local
  ground sample. A planted sole stays at the requested vertical clearance.
- Use `frame.pose.world` directly or feed `frame.pose.skinning` to
  `evaluate_character_deformation`. Root travel is already included.
- The sampler adjusts pelvis height within reach. Invalid rigs, excessive
  landing slopes, missing terrain and unreachable steps return `false` and
  preserve the previous frame. The caller controls stopping or changing track.
  This basic overload samples a single gait and heading. It does not blend between tracks.

The [locomotion test](patch38/tests/locomotion_tests.cpp) checks timing,
support, foot drift, skinned shoe clearance, bone lengths, seeking and error
handling. Run it alone with `ctest --test-dir build-character -C Release -R locomotion_tests --output-on-failure`.

The generated mesh keeps its joint and vertex indexing. The root control's
vertex block now forms the waist between the pelvis and spine. The pelvic
and ankle surfaces follow their joints rigidly to avoid folding at full stride.
Regenerate older procedural meshes to pick up the updated weights and geometry.

## Gait transitions, jumping and landing

Use the track overload to change gait while keeping one continuous stride
clock. The following sequence starts at rest, accelerates into a walk,
runs, jumps, then slows to a walk and stops.

```cpp
#include "mtbx/character/locomotion.hpp"
#include <array>

bool sample_track(const mtbx::procgen::CharacterRig& rig,
                  const mtbx::procgen::Terrain& terrain, double seconds,
                  mtbx::character::LocomotionFrame& frame) {
    using namespace mtbx::character;
    const LocomotionSettings settings{Gait::Idle, 5.0, 4.0, 0.0};
    constexpr std::array<GaitSegment, 7> segments{{
        {Gait::Idle, 2}, {Gait::Walk, 2}, {Gait::Walk, 2},
        {Gait::Run, 2}, {Gait::Run, 4}, {Gait::Walk, 2}, {Gait::Idle, 2}
    }};
    constexpr std::array<Jump, 1> jumps{{{4.06, 4.58}}};
    return sample_locomotion(rig, terrain, settings, {segments, jumps}, seconds, frame);
}
```

Each segment blends to its target over a positive number of alternating
steps. Repeating the current gait holds it. The nominal step time is 0.5 s
for idle or walk and 0.35 s for run. A blend uses the average of the
two step times. The final gait continues after the track ends. Both spans
are non-owning, so keep their arrays alive while sampling.

Jump times are in track seconds. Playback rate scales the whole track.
Each jump needs a supported takeoff and landing, 0.22 s of preparation and
0.26 s of recovery. Schedule events in order with disjoint windows.
The root follows a 9.81 m/s² ballistic arc between the terrain-adjusted
endpoints. Flight duration determines height. Both feet leave contact in
flight and the knees compress during recovery. Read `frame.jump_phase` to
distinguish this action from the brief unsupported part of a running step.
`frame.forward_speed` reports speed along the heading in terrain units per
playback second.

A failed sample leaves the caller's frame intact. The sampler checks the
active jump's endpoints and terrain beneath each sampled sole. It does
not sweep between samples or resolve collisions with scene objects.

The [transition tests](patch38/tests/locomotion_transition_tests.cpp)
cover acceleration, stopping, foot locking and a running jump on rolling
terrain. The [jump tests](patch38/tests/jump_tests.cpp) cover the flight arc,
landing, skinned clearance, invalid events and terrain elevation changes.

## Climbing and stage collision

Use `sample_climb` from `mtbx/character/climbing.hpp` for a generated
humanoid facing a vertical wall with a flat top. It accepts an absolute
progress value from 0 to 1 and the same world heading convention as walking.
The origin is the floor point midway between the feet. The approach distance
is 0.31–0.56 leg lengths and the rise is 1.05–1.55 leg lengths. A short arm
or an unusual rig can further limit reach. The result includes world and skinning
transforms and separate contact states for both hands and both feet.
Regenerate procedural meshes to use the updated torso and knee weights.

In a full repository build, link `mtb_character_stage` and include
`mtbx/character/stage_climbing.hpp`. The adapter uses the existing WindowsNext
`PhysicsCharacter`, `InteractiveStage` and `PhysicsBridge`. Stage coordinates
are metres. Stage X maps to rig Z, stage Y maps to negative rig Y and the lane
sets rig X. A 0.72 × 2.1 m character box fits the default rig.

1. Attach the platformer character to the physics bridge and resolve normal
   motion until it stands on a solid floor. On climb input, call
   `climb.begin(rig, bridge, stage, actor, direction, lane)` on a persistent
   `mtbx::character::StageClimb climb`. Direction is +1 or -1. The nearest
   static or destructible wall must extend to the floor, have at least 0.90
   leg lengths of landing depth and leave the approach and overhead space
   clear. The adapter checks all 120 poses before taking over the body.
2. During the climb, skip normal platformer preparation and resolution for
   this body. Advance the shared world once per 1/60 s tick as usual, then call
   `climb.advance(rig, bridge, stage, actor)` with the same rig. Render
   `climb.frame().pose` and consume `climb.contact().hazard_damage` once per
   successful step. The standing box rises before moving over the lip.
   The adapter checks the live stage and resolves the box on each tick.
3. If the wall moves, disappears or the route becomes blocked, the tick fails.
   Retry after clearing the obstruction or call `climb.cancel()` and resume
   normal physics from the last resolved body position. After a successful
   climb, `climb.active()` becomes false and the actor stands on top.

The stage adapter handles side-view collisions. It uses a conservative clearance
volume for solids and the character box for hazards. It does not simulate
free-roaming 3D collisions or gripping moving platforms. The
[stage test](patch38/tests/stage_climbing_tests.cpp) exercises approach,
blocked attempts, climbing, hazards, provider refusal, walking off and falling
after support disappears. The [pose test](patch38/tests/climbing_tests.cpp)
checks both ends against idle and verifies bone lengths, contacts and mesh
clearance through the climb.

## 3D character collision and platforms

Link `mtb_character_generation` and include `mtbx/character/physics_3d.hpp`.
The world is Y-up in metres. A `World3D` is a non-owning view of oriented
boxes with positive half extents, unit rotations and unique nonzero IDs.
Set each box's centre at the beginning of the tick and its displacement
over the next 1/60 s. Use a zero displacement for fixed scenery.

```cpp
#include "mtbx/character/physics_3d.hpp"
#include "mtbx/character/two_bone_ik.hpp"

bool tick_rider(mtbx::character::CharacterBody& rider,
                mtbx::character::Solid3D& platform) {
    using namespace mtbx::character;
    Contacts3D hit;
    if (!advance_character_3d({&platform, 1}, rider, hit)) return false;
    platform.center = ik_add_scaled(platform.center, platform.displacement, 1);
    return true;
}
```

For multiple actors, simulate all against the same starting world, then
commit the box displacements once. Use copies to discard a rejected tick.
The capsule starts clear of solids with its bottom at `feet`. Set velocity
in X and Z for travel and positive Y to jump. Gravity is automatic.
The sweep uses relative motion, resolves sliding and reports wall, ceiling
and support contacts. A nonzero `support` carries the rider by that box's
translation on the next tick. Jumping releases the rider. Removing the
support lets the character fall. A crush or unresolved overlap returns
false with unchanged outputs. Stop or redirect the obstructed platform.

For level ground use `sample_body_gait` with actual gait time, heading and
the resolved body. It preserves the sampler's sway while placing travel
under physics control. Advance gait time according to distance travelled
relative to support. For a smooth return to walking, use the overload taking
a span of gait segments with initial gait `Gait::Idle` and a first segment of
`{Gait::Walk, 2}`. Use the terrain sampler for heightfield foot alignment.
The 3D sweep supports ramps and fixed orientations during a tick. It does
not sweep rotating platforms or arbitrary triangle meshes.

## Ragdoll and return to control

Include `mtbx/character/ragdoll.hpp`. Use the generated humanoid layout
and regenerate the mesh for the revised joint weights.

1. Call `rag.start(rig, frame.pose, world_velocity)` on a persistent
   `Ragdoll`. Add a local impact with `rag.impact(joint_index, delta_velocity)`.
   Use world coordinates for both velocities. Drive only the ragdoll while
   it owns the pose. The standing capsule is inactive during the fall.
2. Call `rag.advance(world)` once per physics tick and render `rag.pose()`.
   Four substeps simulate 21 joint particles with gravity, joint distance
   and bend constraints, partial self-collision, swept sphere contacts and
   friction. The skeleton evaluator restores exact bone lengths for skinning.
   The root controls the pose and the fingers follow each hand.
3. After 12 quiet ticks on support the state becomes `Resting`. Call
   `rag.recover(world, heading_degrees)` to request a one-second rise.
   A level support beneath the pelvis, clearance for the standing capsule
   and a clear path to idle are required. A refused request leaves the
   character resting. A new impact can wake it.
4. Continue advancing through `Recovering`. Each tick rechecks the scene
   and follows support translation. If a tick fails, retain the previous
   world and pose and retry after resolving the obstruction. For a lost
   support restart the fall from the last pose. At `Recovered`, copy
   `rag.body()` into the active controller and resume gait sampling.

The solver uses approximate joint volumes and a procedural blend to idle.
It does not model joint torques or apply reaction forces to world solids.
See [collision and riding tests](patch38/tests/physics_3d_tests.cpp) and
[ragdoll tests](patch38/tests/ragdoll_tests.cpp) for complete sequences.
