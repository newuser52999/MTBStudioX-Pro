#pragma once
#include "survival_motion_providers.hpp"
#include "audio_gameplay_events.hpp"
#include <cmath>
#include <vector>

namespace mtb::survival {

// Small composition root joining input policy, camera policy and collision.
// The host game/editor owns geometry, animation, inventory and MTBX provider.
class SurvivalRuntime {
    ControlPolicy controls_;
    CameraPolicy camera_;
    MotionProviders motion_;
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
    MotionProviders& motion_providers() { return motion_; }
    const MotionProviders& motion_providers() const { return motion_; }
    const CharacterPose& player() const { return player_; }
    CharacterPose& player() { return player_; }
    bool advance(const ControlInput& input,double seconds,double width,double height,
                 const std::vector<mtb::scene2d::Bounds>& solids) {
        if (!std::isfinite(seconds) || seconds < 0.0 ||
            !std::isfinite(camera_.time_scale()) || camera_.time_scale() <= 0.0) return false;
        const double scaled_seconds = seconds * camera_.time_scale();
        // MotionProviders currently guarantees a maximum integration step of 0.25 s.
        if (!std::isfinite(scaled_seconds) || scaled_seconds > 0.25) return false;
        const double old_x=player_.x,old_y=player_.y;
        auto next=player_;
        if(!motion_.advance(controls_,camera_,input,scaled_seconds,next,width,height,solids))return false;
        const double distance=std::hypot(next.x-old_x,next.y-old_y);
        if(!std::isfinite(distance)||!std::isfinite(footstep_distance_+distance))return false;
        player_=next;
        footstep_distance_+=distance;
        if(footstep_distance_>=1.25){footstep_distance_=std::fmod(footstep_distance_,1.25);if(audio_events_)audio_events_->horror_footstep();}
        return true;
    }
};

} // namespace mtb::survival
