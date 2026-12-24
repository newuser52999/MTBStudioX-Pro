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
