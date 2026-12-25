# Motion matching: integration notes and learning record

Code: `patch38/include/mtbx/character/motion_matching.hpp`, `patch38/src/motion_matching.cpp`,
`patch38/tests/motion_matching_tests.cpp`.

Dependencies: C++20 standard library only. Original code; no third-party source.
The repository has no top-level licence file, so none is added here.

## Method
- Feature distance: `sum_i (w_g (q_i - x_i) / sigma_g)^2`, one deviation `sigma_g` per feature group.
- Search: exact nearest neighbour with two levels of bounding boxes (64 and 16 frames).
  A block is skipped when its distance lower bound cannot beat the best cost.
- Transitions: critically damped offset, `d = 2 ln2 / halflife`,
  `x(t) = e^(-d t) (x0 + (v0 + d x0) t)`.

## Measured
Linux, Intel Xeon 2.1 GHz, g++ -O3, one thread, 500 random queries, synthetic data.
Not measured on the Ryzen AI 9 HX 470 target or with real animation clips.

| Frames | Data | Time per search | Frames examined |
|---|---|---|---|
| 10,000 | smooth | 27 us | 6.4% |
| 10,000 | random | 109 us | 64.1% |
| 100,000 | smooth | 301 us | 5.5% |
| 100,000 | random | 1.2 ms | 67.6% |

## Lesson
Box pruning pays off when neighbouring frames resemble each other, as sine-wave test data does.
On uncorrelated data most frames are still examined. Measure on real clips before relying on it;
at 120 Hz the whole step budget is 8.3 ms.

## Database from the walk and run generator
`patch38/include/mtbx/character/locomotion_motion.hpp` samples `sample_locomotion` on flat ground
(idle, walk, run, and the changes between them), so no captured animation is needed.

    LocomotionMotionSet set;                       // build once
    build_locomotion_motion_set(rig, default_locomotion_clips(), 60.0, set, error);
    MotionMatcher matcher(set.database);
    auto step = matcher.update(dt, locomotion_query(set.features[frame], wanted_speed));
    frame = step.frame;                            // set.sources[frame] = clip and time

Measured on the same Linux machine: 1,620 frames, built in 77 ms; 8.7 us per search, 17.6% of
frames examined. The test drives the matcher at 120 Hz through stand, walk, run, walk and stop.

## Not done
The generator only travels straight, so turning is not matched. The matcher returns a source clip
and time; moving the character root between them, inertializing the joints and showing it in the
editor or application are not done. No captured clips. CPU only; no HIP path.
