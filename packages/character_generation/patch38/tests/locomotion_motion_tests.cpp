#include "mtbx/character/locomotion_motion.hpp"

#include <cmath>
#include <iostream>

namespace {
using namespace mtbx::character;
namespace proc = mtbx::procgen;

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr " failed\n"; return 1; } } while (false)
}  // namespace

int main() {
    const proc::CharacterRecipe recipe{};
    const auto rig = proc::generate_humanoid_rig(recipe).rig;
    const auto clips = default_locomotion_clips();
    LocomotionMotionSet set;
    std::string error;
    CHECK(build_locomotion_motion_set(rig, clips, 60.0, set, error));
    CHECK(set.database.size() == 1620 && set.features.size() == 1620 && set.sources.size() == 1620);

    // Invalid requests report why and leave the set alone.
    CHECK(!build_locomotion_motion_set(rig, {}, 60.0, set, error) && !error.empty());
    CHECK(!build_locomotion_motion_set(rig, clips, 0.0, set, error));
    CHECK(!build_locomotion_motion_set({}, clips, 60.0, set, error));
    CHECK(set.database.size() == 1620);

    // Drive the matcher at the 120 Hz simulation step: stand, walk, run, stop.
    const double walk = recipe.leg_length * 1.20;
    const double run = recipe.leg_length * 1.95 / 0.7;
    const double requests[]{0.0, walk, run, walk, 0.0};
    MotionMatcher matcher(set.database), twin(set.database);
    std::size_t frame = 0, twin_frame = 0;
    for (const double wanted : requests) {
        double travelled = 0.0;
        int counted = 0;
        for (int step = 0; step < 360; ++step) {
            const auto a = matcher.update(1.0F / 120.0F, locomotion_query(set.features[frame], wanted));
            const auto b = twin.update(1.0F / 120.0F, locomotion_query(set.features[twin_frame], wanted));
            CHECK(a.valid && b.valid);
            frame = a.frame;
            twin_frame = b.frame;
            CHECK(frame == twin_frame);  // same input, same frames
            if (step >= 240) {           // the last second, once it has settled
                travelled += set.features[frame][5];  // distance covered in the next second
                ++counted;
            }
        }
        const double mean = travelled / counted;
        std::cout << "asked " << wanted << " u/s, got " << mean << " u/s\n";
        CHECK(std::abs(mean - wanted) < 0.2 * run);
        if (wanted == 0.0) CHECK(mean < 0.25 * walk);
    }

    // A frame's source reproduces the pose it was built from.
    const LocomotionSource source = set.sources[frame];
    proc::Terrain flat{33, 33, 64, 64, {}, {}};
    flat.heights.assign(33 * 33, 0.0);
    LocomotionFrame pose;
    const LocomotionClip& clip = clips[source.clip];
    CHECK(sample_locomotion(rig, flat, {clip.gait, 32, 16}, {clip.segments}, source.seconds, pose));
    CHECK(std::abs((pose.feet[0].sole.z - pose.motion.translation.z) - set.features[frame][14]) < 1e-4);
    return 0;
}
