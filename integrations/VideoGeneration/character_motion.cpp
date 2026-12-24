// Sample the production character runtime. The only names serialized below
// are fixed joint names emitted by generate_humanoid_rig.
#include "mtbx/character/locomotion.hpp"
#include <array>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <string_view>

namespace {
using namespace mtbx::character;
namespace proc = mtbx::procgen;

bool number(std::string_view text, double& value, double low, double high) {
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    return parsed.ec == std::errc{} && parsed.ptr == end && value >= low && value <= high;
}

void xyz(proc::Vec3 v) {
    std::cout << v.x << ',' << v.y << ',' << v.z;
}
}

int main(int argc, char** argv) {
    double height{}, build{}, legs{}, count{}, speed{};
    if (argc != 7 || !number(argv[1], height, 1.4, 2.2) ||
        !number(argv[2], build, 0.85, 1.2) || !number(argv[3], legs, 0.46, 0.54) ||
        !number(argv[4], count, 1, 720) || count != std::floor(count) ||
        !number(argv[5], speed, 0.5, 1.5) ||
        (std::string_view(argv[6]) != "walk" && std::string_view(argv[6]) != "run" &&
         std::string_view(argv[6]) != "idle" && std::string_view(argv[6]) != "journey")) {
        std::cerr << "Expected height, build, leg ratio, frames, speed and idle/walk/run/journey.\n";
        return 1;
    }
    const proc::CharacterRecipe recipe{height, height*0.28*build, height*0.14*build,
                                       height*0.29, height*legs};
    const auto generated = proc::generate_humanoid_rig(recipe);
    if (!generated.status) return 2;
    const auto& rig = generated.rig;
    const proc::Terrain ground{2, 2, 16, 192, {0, 0, 0, 0}, {}};
    LocomotionSettings settings{};
    const std::string_view mode = argv[6];
    settings.gait = mode == "walk" ? Gait::Walk : mode == "run" ? Gait::Run : Gait::Idle;
    constexpr std::array<GaitSegment, 7> journey{{
        {Gait::Idle, 2}, {Gait::Walk, 2}, {Gait::Walk, 2}, {Gait::Run, 2},
        {Gait::Run, 4}, {Gait::Walk, 2}, {Gait::Idle, 2}
    }};
    LocomotionTrack track{};
    if (mode == "journey") track.segments = journey;
    settings.start_x = settings.start_z = 4;
    settings.playback_rate = speed;
    settings.contact.sole_clearance = 0; // The rendered boot already includes the sole.
    std::cout << std::setprecision(16) << R"({"fps":24,"rig":[)";
    for (std::size_t i = 0; i < rig.joints.size(); ++i) {
        const auto& joint = rig.joints[i];
        if (i) std::cout << ',';
        std::cout << "[\"" << joint.name << "\"," << joint.parent << ',';
        xyz(joint.bind_position);
        std::cout << ']';
    }
    std::cout << R"(],"poses":[)";
    // Include the final glTF key at the end of the last video frame.
    for (int i = 0; i <= static_cast<int>(count); ++i) {
        LocomotionFrame frame;
        if (!sample_locomotion(rig, ground, settings, track, i/24.0, frame)) {
            std::cerr << "Unreachable character pose at key " << i << '\n';
            return 3;
        }
        if (i) std::cout << ',';
        std::cout << '[';
        for (std::size_t j = 0; j < frame.pose.world.size(); ++j) {
            const auto& transform = frame.pose.world[j];
            const auto& q = transform.rotation;
            if (j) std::cout << ',';
            std::cout << '[';
            xyz({transform.position.x-settings.start_x, transform.position.y,
                 transform.position.z-settings.start_z});
            std::cout << ',' << q.x << ',' << q.y << ',' << q.z << ',' << q.w << ']';
        }
        std::cout << ']';
    }
    std::cout << "]}\n";
    return std::cout ? 0 : 4;
}
