#include "mtbx/character/locomotion.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include "generated_pose.hpp"
#include "leg_targets.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>
#include <utility>

namespace mtbx::character {
namespace {
using Vec=procgen::Vec3;
constexpr double pi=std::numbers::pi;
struct Cycle {
 double seconds;
 double stride; // multiples of hip-to-sole joint distance
 double stance;
 double lift;
 double arm_swing;
 double elbow_flex;
};
constexpr Cycle walk{1.0,1.20,0.60,0.115,21.0,22.0};
constexpr Cycle run{0.70,1.95,0.36,0.32,38.0,72.0};

struct Side {
 std::size_t hip,knee,ankle,foot,shoulder,elbow;
};

std::size_t find_joint(const procgen::CharacterRig& rig,std::string_view name) {
 std::size_t found=rig.joints.size();
 for(std::size_t i=0;i<rig.joints.size();++i) {
  if(rig.joints[i].name!=name) continue;
  if(found!=rig.joints.size()) return rig.joints.size();
  found=i;
 }
 return found;
}

bool valid_side(const procgen::CharacterRig& rig,const Side& side,std::size_t pelvis,
                std::size_t chest) {
 const auto child=[&](std::size_t i,std::size_t parent) {
  return i<rig.joints.size()&&parent<i&&
         rig.joints[i].parent==static_cast<std::int32_t>(parent);
 };
 return child(side.hip,pelvis)&&child(side.knee,side.hip)&&child(side.ankle,side.knee)&&
        child(side.foot,side.ankle)&&child(side.shoulder,chest)&&child(side.elbow,side.shoulder);
}

void swing_arm(std::vector<LocalJointTransform>& local,const Side& side,
               double sign,double swing,double flex) {
 // Lower the diagonal bind arm, then swing and flex in the sagittal plane.
 const auto lower=quaternion_from_euler_degrees(0,0,-sign*36.0);
 const auto undo=quaternion_from_euler_degrees(0,0,sign*36.0);
 local[side.shoulder].rotation=multiply(quaternion_from_euler_degrees(swing,0,0),lower);
 local[side.elbow].rotation=multiply(undo,multiply(quaternion_from_euler_degrees(-flex,0,0),lower));
}
} // namespace

bool sample_locomotion(const procgen::CharacterRig& rig,const procgen::Terrain& terrain,
 const LocomotionSettings& settings,double seconds,LocomotionFrame& output) {
 if((settings.gait!=Gait::Walk&&settings.gait!=Gait::Run)||
    !std::isfinite(seconds)||seconds<0.0||!std::isfinite(settings.playback_rate)||
    settings.playback_rate<=0.0||!std::isfinite(settings.heading_degrees)||
    !std::isfinite(settings.start_x)||!std::isfinite(settings.start_z)||
    rig.joints.empty()||rig.joints.size()>SkeletonPoseLimits{}.max_joints) return false;
 const bool running=settings.gait==Gait::Run;
 const auto& cycle=running?run:walk;
 const double time=seconds*settings.playback_rate/cycle.seconds;
 if(!std::isfinite(time)) return false;
 const auto id=[&](std::string_view name) { return find_joint(rig,name); };
 const auto pelvis=id("pelvis"),spine=id("spine"),chest=id("chest"),neck=id("neck");
 const std::array<Side,2> sides{{
  {id("left_hip"),id("left_knee"),id("left_ankle"),id("left_foot"),
   id("left_shoulder"),id("left_elbow")},
  {id("right_hip"),id("right_knee"),id("right_ankle"),id("right_foot"),
   id("right_shoulder"),id("right_elbow")}
 }};
 const auto& joints=rig.joints;
 if(id("root")!=0||pelvis>=joints.size()||spine>=joints.size()||chest>=joints.size()||
    neck>=joints.size()||joints[pelvis].parent!=0||
    joints[spine].parent!=static_cast<std::int32_t>(pelvis)||
    joints[chest].parent!=static_cast<std::int32_t>(spine)||
    joints[neck].parent!=static_cast<std::int32_t>(chest)) return false;
 for(const auto& side:sides) if(!valid_side(rig,side,pelvis,chest)) return false;
 const double length=joints[pelvis].bind_position.y;
 if(!std::isfinite(length)||length<=1.0e-8) return false;
 const double stride=length*cycle.stride;
 const double radius=length*foot_radius_ratio;
 const double phase=time-std::floor(time);
 const double angle=2*pi*(phase-cycle.stance*0.5);
 const double step=std::cos(2*angle);
 const double swing=-std::sin(angle);
 LocomotionFrame frame;
 auto& motion=frame.motion;
 motion.yaw_degrees=std::remainder(settings.heading_degrees,360.0);
 const auto heading=quaternion_from_euler_degrees(0,motion.yaw_degrees,0);
 const auto forward=rotate(heading,{0,0,1});
 const auto right=rotate(heading,{1,0,0});
 const Vec origin{settings.start_x,0,settings.start_z};
 const auto center=ik_add_scaled(origin,forward,time*stride);
 const double sway=-length*(running?0.018:0.04)*std::cos(angle);
 motion.translation=ik_add_scaled(center,right,sway);
 TerrainSurfaceSample ground;
 if(!sample_terrain_surface(terrain,center.x,center.z,ground)) return false;
 // Walk over the supporting leg. A runner compresses at midstance instead.
 const double compression=running?0.125+0.055*step:0.073-0.035*step;
 motion.translation.y=ground.position.y+settings.contact.sole_clearance+radius-length*compression;

 std::array<detail::LegTarget,2> targets{};
 double minimum_y=ground.position.y+settings.contact.sole_clearance+radius-0.42*length;
 for(std::size_t i=0;i<sides.size();++i) {
  const auto& side=sides[i];
  auto& foot=frame.feet[i];
  foot.joint=side.foot;
  const double offset=i==0?0.0:0.5;
  const double touchdown=std::floor(time-offset)+offset;
  const double progress=time-touchdown;
  foot.planted=progress<cycle.stance;
  const double u=foot.planted?0.0:(progress-cycle.stance)/(1.0-cycle.stance);
  // Compute anchors from the stride number, never from accumulated root deltas.
  // Cubic interpolation gives zero horizontal speed at lift-off and landing.
  const double blend=u*u*(3.0-2.0*u);
  const double travel=touchdown+0.5*cycle.stance+blend;
  const double lateral=joints[side.foot].bind_position.x;
  const auto track=ik_add_scaled(origin,right,lateral);
  const auto sole=ik_add_scaled(track,forward,stride*travel);
  if(!sample_terrain_surface(terrain,sole.x,sole.z,foot.ground)) return false;

  // Interpolate between the takeoff and landing planes. Sampling the
  // instantaneous normal in midair would snap the foot at grid boundaries.
  const auto from=ik_add_scaled(track,forward,stride*(touchdown+0.5*cycle.stance));
  TerrainSurfaceSample start,end;
  if(!place_foot_on_terrain(terrain,from.x,from.z,settings.contact,start)) return false;
  end=start;
  if(!foot.planted) {
   const auto to=ik_add_scaled(from,forward,stride);
   if(!place_foot_on_terrain(terrain,to.x,to.z,settings.contact,end)) return false;
  }
  const double wave=std::sin(pi*u);
  const double lift=cycle.lift*length*wave*wave;
  foot.sole=sole;
  foot.sole.y=std::max(foot.ground.position.y+settings.contact.sole_clearance,
                       std::lerp(start.position.y,end.position.y,blend))+lift;
  const Vec normal=ik_add_scaled(start.normal,ik_sub(end.normal,start.normal),blend);
  // Toe down after push-off, then toe up before landing. The swing term
  // and its derivative vanish at both contacts.
  const double pitch=(running?0.85:0.45)*wave*wave*(0.38+std::cos(pi*u));
  const auto tilted=ik_add_scaled(normal,forward,pitch);
  const double n=ik_length(tilted);
  if(!std::isfinite(n)||n<=1.0e-8) return false;
  const Vec up{tilted.x/n,tilted.y/n,tilted.z/n};

  const auto& hip=joints[side.hip].bind_position;
  const auto& knee=joints[side.knee].bind_position;
  const auto& ankle=joints[side.ankle].bind_position;
  const double ankle_height=ik_length(ik_sub(ankle,joints[side.foot].bind_position));
  const double reach=0.995*(ik_length(ik_sub(hip,knee))+ik_length(ik_sub(knee,ankle)));
  const auto hip_world=ik_add_scaled(motion.translation,rotate(heading,hip),1.0);
  const auto ankle_target=ik_add_scaled(foot.sole,up,radius+ankle_height);
  const double horizontal=std::hypot(ankle_target.x-hip_world.x,ankle_target.z-hip_world.z);
  if(!std::isfinite(horizontal)||horizontal>=reach) return false;
  // Lower the pelvis enough to reach both targets without stretching a leg.
  const double vertical=std::sqrt((reach-horizontal)*(reach+horizontal));
  // Smooth the switch to the reach limit to avoid a velocity discontinuity.
  const double ceiling=ankle_target.y+vertical-hip.y;
  const double band=0.03*length;
  const double overlap=std::max(0.0,band-std::abs(motion.translation.y-ceiling));
  motion.translation.y=std::min(motion.translation.y,ceiling)-overlap*overlap/(4.0*band);
  minimum_y=std::max(minimum_y,ankle_target.y+0.12*length-hip.y);
  targets[i]={side.foot,{},ik_add_scaled(foot.sole,up,radius),up};
 }
 if(motion.translation.y<minimum_y) return false;
 std::vector<JointLocalRotation> rotations(joints.size());
 const double lean=running?11.0:4.0;
 rotations[spine].pitch_degrees=lean;
 rotations[chest].yaw_degrees=-(running?9.0:5.0)*swing;
 rotations[neck].pitch_degrees=-lean;
 rotations[neck].yaw_degrees=-rotations[chest].yaw_degrees;
 std::vector<LocalJointTransform> local;
 if(!detail::build_local_pose(rig,rotations,motion,local)) return false;
 for(std::size_t i=0;i<sides.size();++i) {
  const auto& side=sides[i];
  const double sign=i==0?-1.0:1.0;
  const auto hip=ik_add_scaled(motion.translation,rotate(heading,joints[side.hip].bind_position),1.0);
  targets[i].knee_pole=ik_add_scaled(hip,forward,length);
  swing_arm(local,side,sign,cycle.elbow_flex*0.5-lean-sign*cycle.arm_swing*swing,
            cycle.elbow_flex);
 }
 if(!detail::solve_leg_targets(rig,local,targets,frame.pose)) return false;
 output=std::move(frame);
 return true;
}
} // namespace mtbx::character
