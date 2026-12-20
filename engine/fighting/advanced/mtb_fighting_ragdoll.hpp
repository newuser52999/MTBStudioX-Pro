// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include "mtb_fighting_engine.hpp"
#include <array>
#include <cstdint>

namespace mtb::fighting::advanced::ragdoll {
inline constexpr std::size_t MaxBones=24;
inline constexpr std::uint8_t NoParent=255;
struct Position {float x=0,y=0,z=0;friend bool operator==(Position,Position)=default;};
struct Rotation {float w=1,x=0,y=0,z=0;friend bool operator==(Rotation,Rotation)=default;};
struct Transform {Position position{};Rotation rotation{};friend bool operator==(Transform,Transform)=default;};
struct Pose {std::array<Transform,MaxBones>bones{};std::uint8_t count=0;};
// Metres, seconds, radians. Ordered parent-before-child rig.
// The root has NoParent; all others have a positive centre distance.
// Collision proxies are spheres, not production MTBX capsules.
struct Bone {
 std::uint8_t parent=NoParent;
 float radius=.08f,inverse_mass=1,inverse_inertia=1;
 float rest_length=.25f,compliance=0;
 Position rest_direction{0,1,0},twist_axis{0,1,0};
 Rotation rest_local_rotation{};
 float swing_limit=.7f,twist_min=-.7f,twist_max=.7f;
};
struct Rig {std::uint64_t revision=0;std::uint8_t count=0;std::array<Bone,MaxBones>bones{};};
struct Body {Transform transform{};Position velocity{},angular_velocity{};friend bool operator==(Body,Body)=default;};
// Presentation checkpoint, never a project file or gameplay/network snapshot.
struct State {
 std::uint64_t rig_revision=0;
 std::uint8_t count=0;
 std::array<Body,MaxBones>bodies{};
 std::uint16_t quiet_ticks=0;
 bool asleep=false;
 friend bool operator==(const State&,const State&)=default;
};
struct Control {
 float drive=0; // active animation position + rotation spring drive, [0,1]
 float floor_y=0;
};
[[nodiscard]] bool valid(const Rig&)noexcept;
[[nodiscard]] bool valid(const Rig&,const Pose&)noexcept;
[[nodiscard]] bool valid(const Rig&,const State&)noexcept;
[[nodiscard]] bool activate(const Rig&,const Pose&,Position velocity,State&)noexcept;
[[nodiscard]] bool kick(const Rig&,State&,std::uint8_t bone,Position linear_impulse,Position angular_impulse)noexcept;
// One 120 Hz tick, four substeps, eight constraint iterations. Failure leaves state unchanged.
[[nodiscard]] bool step(const Rig&,const Pose& target,const Control&,State&)noexcept;
[[nodiscard]] bool mix_pose(const Rig&,const Pose& target,const State&,float blend,Pose&)noexcept;

// Read-only bridge: World owns combat, positions, timers and damage. Host supplies
// the animation skeleton in world-space metres for every authoritative tick.
struct Presentation {
 Id fighter{};
 Frame frame=0;
 State physics{};
 float blend=0;
 std::uint16_t hitstop=0; // prior authoritative tick, for freeze gating
 bool bound=false,active=false;
};
[[nodiscard]] bool bind(const World&,Id,const Rig&,const Pose&,float metres_per_world_unit,Presentation&)noexcept;
[[nodiscard]] bool advance(const World&,const Rig&,const Pose&,float metres_per_world_unit,Presentation&)noexcept;
[[nodiscard]] bool sample(const Rig&,const Pose&,const Presentation&,Pose&)noexcept;
} // namespace mtb::fighting::advanced::ragdoll
