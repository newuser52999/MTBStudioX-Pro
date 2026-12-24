#include "collision_3d.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_set>
#include <utility>

namespace mtbx::character {
namespace detail {
namespace {
constexpr double skin=1e-8;
Vec clamp_point(Vec p,Vec e) {
 return {std::clamp(p.x,-e.x,e.x),std::clamp(p.y,-e.y,e.y),std::clamp(p.z,-e.z,e.z)};
}

// In box space the distance squared is piecewise quadratic. Split the
// capsule axis at slab crossings, then minimise on each interval.
Vec nearest_axis_point(Vec a,Vec d,Vec e) {
 if(d.x==0&&d.z==0) return {a.x,std::clamp(0.0,std::min(a.y,a.y+d.y),std::max(a.y,a.y+d.y)),a.z};
 std::array<double,8> cuts{};
 cuts.fill(1);
 cuts[0]=0;
 std::size_t count=2;
 const auto split=[&](double p,double v,double extent) {
  if(v==0) return;
  for(double plane:{-extent,extent}) {
   const double u=(plane-p)/v;
   if(u>0&&u<1) cuts[count++]=u;
  }
 };
 split(a.x,d.x,e.x);split(a.y,d.y,e.y);split(a.z,d.z,e.z);
 std::sort(cuts.begin(),cuts.end());
 Vec best=a;
 double minimum=HUGE_VAL;
 for(std::size_t i=1;i<count;++i) {
  const double lo=cuts[i-1],hi=cuts[i],mid=(lo+hi)*.5;
  const auto point=ik_add_scaled(a,d,mid);
  const auto delta=ik_sub(point,clamp_point(point,e));
  const Vec derivative{delta.x==0?0:d.x,delta.y==0?0:d.y,delta.z==0?0:d.z};
  const double rate=ik_dot(derivative,derivative);
  const double u=rate>0?std::clamp(mid-ik_dot(delta,derivative)/rate,lo,hi):mid;
  const auto p=ik_add_scaled(a,d,u);
  const auto diff=ik_sub(p,clamp_point(p,e));
  const double square=ik_dot(diff,diff);
  if(square<minimum) { minimum=square;best=p; }
 }
 return best;
}
}

bool valid_world(World3D world) {
 std::unordered_set<std::uint64_t> ids;
 for(const auto& object:world) {
  const auto& q=object.rotation;
  const auto e=object.half_extent;
  const double norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
  if(!object.id||!ids.insert(object.id).second||!finite_vec3(object.center)||
     !finite_vec3(object.displacement)||!finite_vec3(add(object.center,object.displacement))||
     !finite_vec3(e)||std::min({e.x,e.y,e.z})<=0||
     !std::isfinite(norm)||std::abs(norm-1)>1e-9) return false;
 }
 return true;
}

Separation separate(const Solid3D& box,double time,Vec bottom,double segment,double radius) {
 const auto center=ik_add_scaled(box.center,box.displacement,time);
 const auto inverse=conjugate(box.rotation);
 const auto a=rotate(inverse,ik_sub(bottom,center));
 const auto e=box.half_extent;
 const auto p=segment==0?a:nearest_axis_point(a,rotate(inverse,{0,segment,0}),e);
 const auto diff=ik_sub(p,clamp_point(p,e));
 const double dist=ik_length(diff);
 if(dist>0) return {dist-radius,rotate(box.rotation,scaled(diff,1/dist))};
 // Interior sphere, e.g. after a ragdoll distance constraint. Project to
 // the closest face. Initial capsule penetration is rejected by sweep.
 const double x=e.x-std::abs(p.x),y=e.y-std::abs(p.y),z=e.z-std::abs(p.z);
 const double depth=std::min({x,y,z});
 const Vec normal=depth==x?Vec{std::copysign(1.,p.x),0,0}:
                  depth==y?Vec{0,std::copysign(1.,p.y),0}:Vec{0,0,std::copysign(1.,p.z)};
 return {-depth-radius,rotate(box.rotation,normal)};
}

bool sweep(World3D world,double time,double duration,Vec bottom,double segment,
           double radius,Vec movement,Hit& hit) {
 for(const auto& box:world) {
  const auto relative=ik_add_scaled(movement,box.displacement,-duration);
  double u=0;
  // Advance to the current separating plane. Convexity makes this a
  // lower bound on impact time, including at rounded edges and corners.
  for(int iteration=0;u<=hit.time;++iteration) {
   if(iteration==40) return false;
   const auto s=separate(box,time,ik_add_scaled(bottom,relative,u),segment,radius);
   if(!std::isfinite(s.gap)||s.gap < -skin) return false;
   const double approach=-ik_dot(relative,s.normal);
   if(approach<=1e-11) break;
   if(s.gap<=skin) {
    if(u<hit.time||!hit.object||box.id<hit.object->id) hit={&box,u,s.normal};
    break;
   }
   u+=s.gap/approach;
  }
 }
 return true;
}
}

namespace {
using namespace detail;
constexpr double walkable=.7;
bool valid_body(const CharacterBody& body) {
 return finite_vec3(body.feet)&&finite_vec3(body.velocity)&&std::isfinite(body.radius)&&
        std::isfinite(body.height)&&body.radius>1e-5&&body.height>=2*body.radius;
}
}

bool advance_character_3d(World3D world,CharacterBody& body,Contacts3D& contacts) {
 if(!valid_world(world)||!valid_body(body)) return false;
 const double radius=body.radius,segment=body.height-2*radius;
 auto bottom=add(body.feet,{0,radius,0});
 auto velocity=body.velocity;
 Vec carry{},ground{};
 for(const auto& box:world) if(box.id==body.support&&velocity.y<=0) {
  const auto s=separate(box,0,bottom,segment,radius);
  if(s.gap<=1e-7&&s.normal.y>=walkable) { carry=box.displacement;ground=s.normal; }
 }
 velocity.y-=9.81*physics_step;
 auto travel=add(scaled(velocity,physics_step),carry);
 if(ground.y>0) {
  // Follow descending ramps even when the slope drops faster than gravity.
  const double approach=ik_dot(ground,ik_sub(travel,carry));
  if(approach>0) travel.y-=approach/ground.y;
 }
 Contacts3D result;
 double time=0;
 for(int iteration=0;time<1;++iteration) {
  if(iteration==12) return false;
  const double left=1-time;
  Hit hit;
  if(!sweep(world,time,left,bottom,segment,radius,scaled(travel,left),hit)) return false;
  bottom=ik_add_scaled(bottom,travel,left*hit.time);
  if(!hit.object) break;
  time+=left*hit.time;
  if(!result.first_hit) result.first_hit=hit.object->id;
  const auto n=hit.normal;
  if(n.y>=walkable) {
   // Discard gravity on a slope and follow its tangent without changing
   // the requested horizontal velocity.
   const auto relative=ik_sub(travel,hit.object->displacement);
   travel.y-=ik_dot(relative,n)/n.y;
   velocity.y=0;
  } else {
   if(n.y<=-walkable) result.ceiling=true;
   else result.wall=true;
   travel=ik_add_scaled(travel,n,-ik_dot(ik_sub(travel,hit.object->displacement),n));
   velocity=ik_add_scaled(velocity,n,-std::min(0.,ik_dot(velocity,n)));
  }
 }
 std::uint64_t support=0;
 for(const auto& box:world) {
  const auto s=separate(box,1,bottom,segment,radius);
  if(!std::isfinite(s.gap)||s.gap < -1e-7) return false;
  if(s.gap<=1e-7&&s.normal.y>=walkable&&
     (!support||s.normal.y>result.ground_normal.y||
      (s.normal.y==result.ground_normal.y&&box.id<support))) {
   support=box.id;
   result.ground_normal=s.normal;
  }
 }
 if(!finite_vec3(bottom)||!finite_vec3(velocity)) return false;
 body.feet=add(bottom,{0,-radius,0});
 if(support&&velocity.y<0) velocity.y=0;
 body.velocity=velocity;
 body.support=support;
 contacts=result;
 return true;
}

bool sample_body_gait(const procgen::CharacterRig& rig,const CharacterBody& body,Gait gait,
                      double heading,double seconds,LocomotionFrame& output) {
 return sample_body_gait(rig,body,gait,{},heading,seconds,output);
}

bool sample_body_gait(const procgen::CharacterRig& rig,const CharacterBody& body,Gait gait,
                      std::span<const GaitSegment> segments,double heading,double seconds,
                      LocomotionFrame& output) {
 if(!valid_body(body)||!std::isfinite(seconds)||seconds<0) return false;
 const double phase=segments.empty()?std::fmod(seconds,gait==Gait::Run?.7:1.):seconds;
 // Leave room for the longest supported stride and its next contact.
 const double origin=32+phase*12;
 const procgen::Terrain plane{2,2,2*origin,2*origin,{0,0,0,0},{}};
 LocomotionFrame frame;
 if(!sample_locomotion(rig,plane,{gait,origin,origin,heading},{segments},phase,frame)) return false;
 const auto root=frame.motion.translation;
 const auto forward=rotate(quaternion_from_euler_degrees(0,frame.motion.yaw_degrees,0),{0,0,1});
 // Remove only forward travel. Keep lateral sway and vertical compression.
 const Vec start{origin,0,origin};
 const auto center=ik_add_scaled(start,forward,ik_dot(ik_sub(root,start),forward));
 const auto shift=ik_sub(body.feet,center);
 frame.motion.translation=add(root,shift);
 for(auto& foot:frame.feet) {
  foot.sole=add(foot.sole,shift);
  foot.ground.position=add(foot.ground.position,shift);
  if(!body.support) foot.planted=false;
 }
 for(auto& joint:frame.pose.world) joint.position=add(joint.position,shift);
 for(auto& joint:frame.pose.skinning) joint.translation=add(joint.translation,shift);
 output=std::move(frame);
 return true;
}
}
