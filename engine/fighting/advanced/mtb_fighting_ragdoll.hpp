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
// Local-axis capsules; half_length == 0 is exactly the legacy sphere.
struct Bone {
 std::uint8_t parent=NoParent;
 float radius=.08f,inverse_mass=1,inverse_inertia=1;
 float rest_length=.25f,compliance=0;
 Position rest_direction{0,1,0},twist_axis{0,1,0};
 Rotation rest_local_rotation{};
 float swing_limit=.7f,twist_min=-.7f,twist_max=.7f;
 float capsule_half_length=0;
 Position capsule_axis{0,1,0};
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
// Presentation-only grapple anchors; active constraints supplied by caller from
// authored assets, never inferred from a rendered skeleton. Offsets in local metres.
inline constexpr std::size_t MaxPairAnchors=4;
struct PairAnchor {
 std::uint8_t bone_a=0,bone_b=0;
 Position local_a{},local_b{};
 float compliance=0;
 // Optional suppression for intentionally held bone pairs (both rigs only).
 bool suppress_contact=false;
 // Optional relative orientation cone/hinge, in A's authored local frame.
 bool limit_rotation=false;
 Rotation rest_relative{};
 Position twist_axis{0,1,0};
 float swing_limit=.7f,twist_min=-.7f,twist_max=.7f;
};
struct PairConstraints {
 std::uint8_t count=0;
 std::array<PairAnchor,MaxPairAnchors>anchors{};
};
[[nodiscard]] bool valid(const Rig&,const Rig&,const PairConstraints&)noexcept;
// Joint 120-Hz solve (one call for BOTH states, not after individual step).
// Pair states must be distinct; on any validation/solver failure neither changes.
[[nodiscard]] bool step_pair(const Rig&,const Pose&,const Control&,State&,
                             const Rig&,const Pose&,const Control&,State&,
                             const PairConstraints&)noexcept;
// Optional equal/opposite impulse at a shared contact midpoint; the two
// authored local anchors must be within two centimetres. Strict
// cap rejection preserves atomicity and avoids truncating the momentum pair.
// Do not use on top of authoritative World throw-velocity handoff.
[[nodiscard]] bool apply_pair_impulse(const Rig&,State&,const Rig&,State&,
                                      const PairAnchor&,Position impulse_on_b)noexcept;
[[nodiscard]] bool mix_pose(const Rig&,const Pose& target,const State&,float blend,Pose&)noexcept;

// Read-only bridge: World owns combat, positions, timers and damage. Host supplies
// the animation skeleton in world-space metres for every authoritative tick.
struct Presentation {
 Id fighter{},held_partner{};
 Frame frame=0;
 State physics{};
 float blend=0;
 std::uint16_t hitstop=0; // prior authoritative tick, for freeze gating
 bool bound=false,active=false,held_pair=false;
};
[[nodiscard]] bool bind(const World&,Id,const Rig&,const Pose&,float metres_per_world_unit,Presentation&)noexcept;
[[nodiscard]] bool advance(const World&,const Rig&,const Pose&,float metres_per_world_unit,Presentation&)noexcept;
// Optional joint presentation update only while World owns this exact pair.
// Call instead of individual advance for these two presentations on held ticks.
// On the first non-held tick, use individual advance to hand off once.
[[nodiscard]] bool advance_grapple_pair(const World&,
    const Rig&,const Pose&,const Control&,Presentation& attacker,
    const Rig&,const Pose&,const Control&,Presentation& defender,
    const PairConstraints&)noexcept;
[[nodiscard]] bool sample(const Rig&,const Pose&,const Presentation&,Pose&)noexcept;
} // namespace mtb::fighting::advanced::ragdoll
