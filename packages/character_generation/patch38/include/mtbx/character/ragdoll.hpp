#pragma once
#include "mtbx/character/physics_3d.hpp"

namespace mtbx::character {

enum class RagdollState { Inactive, Falling, Resting, Recovering, Recovered };

// Positions use the generated humanoid's joint order. The root is a control,
// fingers follow the hands. Velocities and impacts are in world metres/s.
class Ragdoll {
public:
 [[nodiscard]] bool start(const procgen::CharacterRig&,const CharacterPose&,
                          procgen::Vec3 velocity={});
 [[nodiscard]] bool impact(std::size_t joint,procgen::Vec3 delta_velocity);
 [[nodiscard]] bool advance(World3D);
 [[nodiscard]] bool recover(World3D,double heading_degrees);
 RagdollState state() const { return state_; }
 const CharacterPose& pose() const { return pose_; }
 // Ready for advance_character_3d once state() is Recovered.
 const CharacterBody& body() const { return body_; }
 static constexpr unsigned recovery_ticks=60;
private:
 struct Constraint { std::size_t a,b; double minimum,maximum; };
 using Points=std::array<procgen::Vec3,22>;
 using Rotations=std::array<Quaternion,22>;
 procgen::CharacterRig rig_;
 std::vector<Constraint> constraints_;
 std::array<double,22> radius_{},weight_{};
 Points positions_{},velocities_{};
 CharacterPose pose_;
 CharacterBody body_;
 RagdollState state_{RagdollState::Inactive};
 unsigned quiet_{},tick_{};
 Rotations from_{},to_{};
 double start_height_{},end_height_{};

 bool simulate(World3D);
 bool rebuild();
 bool construct(const Rotations&,procgen::Vec3 pelvis);
 bool resolve_pose(World3D);
 bool rise(World3D);
};
}
