#include "mtbx/character/locomotion_motion.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace mtbx::character {
namespace {

using Vec = procgen::Vec3;

// Large enough that no clip can walk off it.
constexpr int cells = 64;
constexpr double extent = 1024.0;
constexpr double max_clip_seconds = 60.0;
constexpr double velocity_step = 1.0 / 120.0;

std::size_t pelvis_of(const procgen::CharacterRig& rig) {
    for (std::size_t i = 0; i < rig.joints.size(); ++i)
        if (rig.joints[i].name == "pelvis") return i;
    return rig.joints.size();
}

}  // namespace

std::vector<LocomotionClip> default_locomotion_clips() {
    using G = Gait;
    return {
        {G::Idle, {}, 2.0},
        {G::Walk, {}, 4.0},
        {G::Run, {}, 4.0},
        {G::Idle, {{G::Idle, 2}, {G::Walk, 2}, {G::Walk, 4}, {G::Idle, 2}}, 6.0},
        {G::Walk, {{G::Walk, 2}, {G::Run, 2}, {G::Run, 4}, {G::Walk, 2}}, 6.0},
        {G::Idle, {{G::Idle, 2}, {G::Run, 2}, {G::Run, 4}, {G::Idle, 2}}, 5.0},
    };
}

bool build_locomotion_motion_set(const procgen::CharacterRig& rig,
                                 std::span<const LocomotionClip> clips, double frame_rate,
                                 LocomotionMotionSet& output, std::string& error) {
    if (clips.empty() || !std::isfinite(frame_rate) || frame_rate < 1.0 || frame_rate > 240.0) {
        error = "no clips, or frame rate outside 1 to 240";
        return false;
    }
    const std::size_t pelvis = pelvis_of(rig);
    if (pelvis >= rig.joints.size()) {
        error = "rig has no pelvis";
        return false;
    }
    procgen::Terrain flat{cells + 1, cells + 1, extent, extent, {}, {}};
    flat.heights.assign(static_cast<std::size_t>((cells + 1) * (cells + 1)), 0.0);

    LocomotionMotionSet next;
    std::vector<MotionSample> samples;
    for (std::size_t c = 0; c < clips.size(); ++c) {
        const LocomotionClip& clip = clips[c];
        if (!(clip.seconds > 0.0 && clip.seconds <= max_clip_seconds)) {
            error = "clip " + std::to_string(c) + " length must be above 0 and at most 60 s";
            return false;
        }
        const LocomotionSettings settings{clip.gait, extent / 2, extent / 4};
        const LocomotionTrack track{clip.segments};
        const auto sample = [&](double t, LocomotionFrame& frame) {
            return sample_locomotion(rig, flat, settings, track, t, frame);
        };
        const auto count = static_cast<std::size_t>(std::floor(clip.seconds * frame_rate));
        for (std::size_t n = 0; n < count; ++n) {
            const double t = static_cast<double>(n) / frame_rate;
            LocomotionFrame now, soon;
            if (!sample(t, now) || !sample(t + velocity_step, soon)) {
                error = "clip " + std::to_string(c) + " cannot be sampled";
                return false;
            }
            // Heading is zero, so character space is world axes about the root.
            const Vec root = now.motion.translation;
            MotionFeatures f{};
            std::size_t at = 0;
            const auto put = [&](double v) { f[at++] = static_cast<float>(v); };
            for (int k = 1; k <= 3; ++k) {
                LocomotionFrame later;
                if (!sample(t + motion_trajectory_seconds * k / 3.0, later)) {
                    error = "clip " + std::to_string(c) + " cannot be sampled ahead";
                    return false;
                }
                put(later.motion.translation.x - root.x);
                put(later.motion.translation.z - root.z);
            }
            for (int k = 0; k < 3; ++k) {
                put(0.0);
                put(1.0);
            }
            for (const FootState& foot : now.feet) {
                put(foot.sole.x - root.x);
                put(foot.sole.y - root.y);
                put(foot.sole.z - root.z);
            }
            const auto velocity = [&](Vec from, Vec to) {
                put((to.x - from.x) / velocity_step);
                put((to.y - from.y) / velocity_step);
                put((to.z - from.z) / velocity_step);
            };
            velocity(now.feet[0].sole, soon.feet[0].sole);
            velocity(now.feet[1].sole, soon.feet[1].sole);
            velocity(now.pose.world[pelvis].position, soon.pose.world[pelvis].position);
            samples.push_back({f, static_cast<std::uint32_t>(c)});
            next.features.push_back(f);
            next.sources.push_back({static_cast<std::uint32_t>(c), t});
        }
    }
    if (!next.database.build(samples, {}, error)) return false;
    output = std::move(next);
    return true;
}

MotionFeatures locomotion_query(const MotionFeatures& current, double forward_speed) noexcept {
    MotionFeatures query = current;
    const double speed = std::isfinite(forward_speed) ? std::max(0.0, forward_speed) : 0.0;
    for (std::size_t k = 0; k < 3; ++k) {
        const double ahead = motion_trajectory_seconds * static_cast<double>(k + 1) / 3.0;
        query[2 * k] = 0.0F;
        query[2 * k + 1] = static_cast<float>(speed * ahead);
        query[6 + 2 * k] = 0.0F;
        query[7 + 2 * k] = 1.0F;
    }
    return query;
}

}  // namespace mtbx::character
