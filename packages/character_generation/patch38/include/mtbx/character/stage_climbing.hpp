#pragma once
#include "mtbx/character/climbing.hpp"
#include <platformer_physics_character.hpp>

namespace mtbx::character {

// Stage +X is rig +Z, stage +Y is rig -Y. One stage unit is one metre.
// The host owns the stage, provider and character throughout the climb.
class StageClimb {
public:
 static constexpr unsigned ticks=120; // 60 Hz
 bool begin(const procgen::CharacterRig&,mtb::stage::PhysicsBridge&,
            const mtb::stage::InteractiveStage&,mtb::platformer::PhysicsCharacter&,
            int direction,double lane=0);
 // Replaces normal platformer control for this body for one tick.
 // A refused step leaves the last resolved pose in place.
 bool advance(const procgen::CharacterRig&,mtb::stage::PhysicsBridge&,
              const mtb::stage::InteractiveStage&,mtb::platformer::PhysicsCharacter&);
 bool active() const { return tick_<ticks; }
 void cancel() { tick_=ticks; }
 const ClimbFrame& frame() const { return frame_; }
 const mtb::stage::PhysicsBridge::CharacterResolution& contact() const { return contact_; }
 std::uint64_t ledge_id() const { return ledge_; }
private:
 unsigned tick_{ticks};
 std::uint64_t ledge_{},body_{};
 ClimbPath path_{};
 mtb::scene2d::Bounds wall_{},start_{};
 ClimbFrame frame_{};
 mtb::stage::PhysicsBridge::CharacterResolution contact_{};
};
}
