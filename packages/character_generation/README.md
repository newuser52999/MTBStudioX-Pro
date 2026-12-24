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
  This API samples a single gait and heading. It does not blend between tracks.

The [locomotion test](patch38/tests/locomotion_tests.cpp) checks timing,
support, foot drift, skinned shoe clearance, bone lengths, seeking and error
handling. Run it alone with `ctest --test-dir build-character -C Release -R locomotion_tests --output-on-failure`.

The generated mesh keeps its joint and vertex indexing. The root control's
vertex block now forms the waist between the pelvis and spine. The pelvic
and ankle surfaces follow their joints rigidly to avoid folding at full stride.
Regenerate older procedural meshes to pick up the updated weights and geometry.
