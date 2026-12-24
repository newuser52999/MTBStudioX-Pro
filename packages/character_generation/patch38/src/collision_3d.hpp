#pragma once
#include "mtbx/character/physics_3d.hpp"
#include "mtbx/character/two_bone_ik.hpp"

namespace mtbx::character::detail {
using Vec=procgen::Vec3;
inline Vec scaled(Vec v,double s) { return {v.x*s,v.y*s,v.z*s}; }
inline Vec add(Vec a,Vec b) { return ik_add_scaled(a,b,1); }
inline Quaternion conjugate(Quaternion q) { return {-q.x,-q.y,-q.z,q.w}; }
struct Separation {
 double gap{};
 Vec normal{};
};
bool valid_world(World3D);
Separation separate(const Solid3D&,double time,Vec bottom,double segment,double radius);
struct Hit {
 const Solid3D* object{};
 double time{1};
 Vec normal{};
};
// Time and duration are fractions of the current physics tick.
bool sweep(World3D,double time,double duration,Vec bottom,double segment,double radius,
           Vec movement,Hit&);
}
