#pragma once
#include "survival_collision.hpp"
#include "audio_gameplay_events.hpp"
#include <cmath>
#include <vector>

namespace mtb::survival {

// Small composition root joining input policy, camera policy and collision.
// The host game/editor owns geometry, animation, inventory and MTBX provider.
class SurvivalRuntime {
    ControlPolicy controls_;
    CameraPolicy camera_;
    CharacterPose player_{};
    mtb::audio::GameplayAudioEvents* audio_events_=nullptr;
    double footstep_distance_=0;
public:
    void set_audio_events(mtb::audio::GameplayAudioEvents* events){audio_events_=events;}
    void notify_door(){if(audio_events_)audio_events_->horror_door();}
    void notify_threat(){if(audio_events_)audio_events_->horror_threat();}
    void notify_item_pickup(){if(audio_events_)audio_events_->horror_item_pickup();}
    void notify_puzzle(){if(audio_events_)audio_events_->horror_puzzle();}
    void notify_heartbeat(){if(audio_events_)audio_events_->horror_heartbeat();}
    ControlPolicy& controls() { return controls_; }
    CameraPolicy& camera() { return camera_; }
    const CharacterPose& player() const { return player_; }
    CharacterPose& player() { return player_; }
    bool advance(const ControlInput& input,double seconds,double width,double height,
                 const std::vector<mtb::scene2d::Bounds>& solids) {
        const double old_x=player_.x,old_y=player_.y;
        if(!advance_with_collision(controls_,camera_,input,seconds,player_,width,height,solids))return false;
        footstep_distance_+=std::hypot(player_.x-old_x,player_.y-old_y);
        if(footstep_distance_>=1.25){footstep_distance_=std::fmod(footstep_distance_,1.25);if(audio_events_)audio_events_->horror_footstep();}
        return true;
    }
};

} // namespace mtb::survival
