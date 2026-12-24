#include "locomotion_plan.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace mtbx::character::detail {
namespace {
using Vec=procgen::Vec3;
Vec interpolate(Vec a,Vec b,double u) {
 return {std::lerp(a.x,b.x,u),std::lerp(a.y,b.y,u),std::lerp(a.z,b.z,u)};
}
bool supported(const PosePlan& plan) {
 return plan.frame.feet[0].planted||plan.frame.feet[1].planted;
}
}

bool apply_jump(const procgen::Terrain& terrain,const LocomotionSettings& settings,
                const Jump& jump,double time,double length,
                const PosePlan& start,const PosePlan& end,PosePlan& plan) {
 if(!supported(start)||!supported(end)) return false;
 const double duration=jump.landing-jump.takeoff;
 const auto a=start.frame.motion.translation;
 const auto b=end.frame.motion.translation;
 constexpr double gravity=9.81;
 const double rise=0.5*gravity*duration*duration;
 // The root must leave the takeoff point rising and reach the landing
 // point descending. Include the actual elevation difference in both speeds.
 if(!std::isfinite(rise)||rise<=std::abs(b.y-a.y)) return false;
 auto& frame=plan.frame;
 if(time<jump.takeoff||time>=jump.landing) {
  const bool preparing=time<jump.takeoff;
  frame.jump_phase=preparing?JumpPhase::Preparation:JumpPhase::Landing;
  const double window=preparing?preparation_seconds:recovery_seconds;
  const double away=preparing?jump.takeoff-time:time-jump.landing;
  const double u=std::clamp(away/window,0.0,1.0);
  const double speed=(rise+(preparing?b.y-a.y:a.y-b.y))/duration;
  // Cubic compression starts at the vertical flight speed and eases
  // back to the gait with zero displacement and velocity.
  const double weight=u*(1-u)*(1-u);
  const double depth=std::min(speed*window,1.1*length)*weight;
  auto& y=frame.motion.translation.y;
  y=std::max(plan.minimum_y,y-depth);
  plan.lean+=65.0*weight;
  plan.arm_bias+=(preparing?155.0:-70.0)*weight;
  return true;
 }

 const double u=(time-jump.takeoff)/duration;
 const double arc=rise*u*(1.0-u);
 const double wave=std::sin(std::numbers::pi*u);
 const double tuck=wave*wave;
 frame.jump_phase=JumpPhase::Flight;
 frame.motion=start.frame.motion;
 frame.motion.translation=interpolate(a,b,u);
 frame.motion.translation.y+=arc;
 const auto forward=rotate(quaternion_from_euler_degrees(0,frame.motion.yaw_degrees,0),{0,0,1});
 frame.forward_speed=ik_dot(ik_sub(b,a),forward)/duration*settings.playback_rate;
 if(!finite_vec3(frame.motion.translation)||!std::isfinite(frame.forward_speed)) return false;
 plan.lean=std::lerp(start.lean,end.lean,u)+5.0*tuck;
 plan.twist=std::lerp(start.twist,end.twist,u)*(1.0-tuck);
 plan.swing=std::lerp(start.swing,end.swing,u)*(1.0-tuck);
 plan.flex=std::lerp(std::lerp(start.flex,end.flex,u),48.0,tuck);
 plan.arm_bias=-48.0*tuck;

 for(std::size_t i=0;i<frame.feet.size();++i) {
  const auto& from=start.frame.feet[i];
  const auto& to=end.frame.feet[i];
  auto& foot=frame.feet[i];
  foot.joint=from.joint;
  foot.planted=false;
  // Ease the horizontal speed to zero at each supported endpoint while
  // the body travels ballistically. Keep the correction local to contact.
  double travel=u;
  if(from.planted) travel-=u*std::pow(1.0-u,8);
  if(to.planted) travel+=(1.0-u)*std::pow(u,8);
  foot.sole=interpolate(from.sole,to.sole,travel);
  foot.sole.y=std::lerp(from.sole.y,to.sole.y,u)+arc+0.14*length*tuck;
  if(!sample_terrain_surface(terrain,foot.sole.x,foot.sole.z,foot.ground)||
     foot.sole.y+1e-9<foot.ground.position.y+settings.contact.sole_clearance) return false;
  const auto normal=interpolate(start.targets[i].up,end.targets[i].up,u);
  const double magnitude=ik_length(normal);
  if(!std::isfinite(magnitude)||magnitude<1e-8) return false;
  const Vec up{normal.x/magnitude,normal.y/magnitude,normal.z/magnitude};
  // During flight the root must stay on the arc. Tuck the foot further
  // if a long downhill step would otherwise overextend the leg.
  const auto& leg=start.legs[i];
  const double offset=length*foot_radius_ratio+leg.ankle_height;
  const auto ankle=ik_add_scaled(foot.sole,up,offset);
  const double vertical=leg.vertical(frame.motion.translation,ankle);
  if(vertical<0.0) return false;
  const double hip_y=frame.motion.translation.y+leg.hip_offset.y;
  foot.sole.y=std::max(foot.sole.y,hip_y-vertical-up.y*offset);
  plan.targets[i]={foot.joint,{},ik_add_scaled(foot.sole,up,length*foot_radius_ratio),up};
 }
 return true;
}
} // namespace mtbx::character::detail
