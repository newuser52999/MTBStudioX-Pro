#pragma once
#include "survival_collision.hpp"
#include <vector>

namespace mtb::survival {

// Small composition root joining input policy, camera policy and collision.
// The host game/editor owns geometry, animation, inventory and MTBX provider.
class SurvivalRuntime {
    ControlPolicy controls_;
    CameraPolicy camera_;
    CharacterPose player_{};
public:
    ControlPolicy& controls() { return controls_; }
    CameraPolicy& camera() { return camera_; }
    const CharacterPose& player() const { return player_; }
    CharacterPose& player() { return player_; }
    bool advance(const ControlInput& input,double seconds,double width,double height,
                 const std::vector<mtb::scene2d::Bounds>& solids) {
        return advance_with_collision(controls_,camera_,input,seconds,player_,width,height,solids);
    }
};

} // namespace mtb::survival
