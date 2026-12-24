#include "mtbx/character/locomotion.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include "generated_pose.hpp"
#include "locomotion_plan.hpp"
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

// Use the same continuous stride clock for body motion and foot contacts.
// Integrating smoothstep gives distance and elapsed time at any phase, so
// changing cadence never resets a step or repositions a planted foot.
double smooth(double u) { return u*u*(3.0-2.0*u); }
double integral(double u) { return u*u*u*(1.0-0.5*u); }
bool valid(Gait g) { return g==Gait::Idle||g==Gait::Walk||g==Gait::Run; }
double period(Gait g) { return g==Gait::Run?run.seconds:walk.seconds; }
double stride(Gait g) { return g==Gait::Idle?0.0:(g==Gait::Run?run.stride:walk.stride); }

struct StrideSample {
 double distance; // in leg lengths
 double moving;
 double running;
 double speed;
 double stance() const { return std::lerp(walk.stance,run.stance,running); }
};

struct StrideClock {
 Gait initial;
 std::span<const GaitSegment> segments;

 double phase_at(double seconds) const {
  double phase=0;
  Gait gait=initial;
  for(const auto& segment:segments) {
   const double cycles=0.5*segment.steps;
   const double a=period(gait),b=period(segment.target);
   const double duration=cycles*(a+b)*0.5;
   if(seconds<duration) {
    if(a==b) return phase+seconds/a;
    // The integral is strictly increasing since both periods are positive.
    double lo=0,hi=1;
    for(int iteration=0;iteration<52;++iteration) {
     const double u=(lo+hi)*0.5;
     if(cycles*(a*u+(b-a)*integral(u))<seconds) lo=u;
     else hi=u;
    }
    return phase+cycles*hi;
   }
   seconds-=duration;
   phase+=cycles;
   gait=segment.target;
  }
  return phase+seconds/period(gait);
 }

 StrideSample at(double phase) const {
  Gait gait=initial;
  double distance=0;
  if(phase>=0) for(const auto& segment:segments) {
   const double cycles=0.5*segment.steps;
   const double a=stride(gait),b=stride(segment.target);
   if(phase<cycles) {
    const double u=phase/cycles,w=smooth(u);
    const double moving=std::lerp(gait==Gait::Idle?0.0:1.0,segment.target==Gait::Idle?0.0:1.0,w);
    const double running=std::lerp(gait==Gait::Run?1.0:0.0,segment.target==Gait::Run?1.0:0.0,w);
    return {distance+cycles*(a*u+(b-a)*integral(u)),moving,running,
            std::lerp(a,b,w)/std::lerp(period(gait),period(segment.target),w)};
   }
   phase-=cycles;
   distance+=cycles*(a+b)*0.5;
   gait=segment.target;
  }
  return {distance+phase*stride(gait),gait==Gait::Idle?0.0:1.0,
          gait==Gait::Run?1.0:0.0,stride(gait)/period(gait)};
 }

 double anchor(double touchdown) const {
  const auto start=at(touchdown);
  if(start.moving==0.0) return start.distance;
  // A stance straddling a stop must finish with both feet beside the root.
  const auto next=at(touchdown+0.5);
  if(next.moving==0.0) return next.distance;
  return at(touchdown+0.5*start.stance()).distance;
 }
};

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
               double sign,double swing,double flex,double clearance) {
 // Lower the diagonal bind arm, then swing and flex in the sagittal plane.
 const auto lower=quaternion_from_euler_degrees(0,0,-sign*(36.0-clearance));
 const auto undo=quaternion_from_euler_degrees(0,0,sign*(36.0-clearance));
 local[side.shoulder].rotation=multiply(quaternion_from_euler_degrees(swing,0,0),lower);
 local[side.elbow].rotation=multiply(undo,multiply(quaternion_from_euler_degrees(-flex,0,0),lower));
}
bool ground_plan(const procgen::CharacterRig& rig,const procgen::Terrain& terrain,
                 const LocomotionSettings& settings,const StrideClock& clock,
                 const std::array<Side,2>& sides,double length,double seconds,
                 detail::PosePlan& plan) {
 const auto& joints=rig.joints;
 const double time=clock.phase_at(seconds);
 if(!std::isfinite(time)) return false;
 const auto state=clock.at(time);
 const auto gait_blend=[&](double walking,double running) {
  return std::lerp(walking,running,state.running);
 };
 const double radius=length*foot_radius_ratio;
 const double phase=time-std::floor(time);
 const double angle=2*pi*(phase-state.stance()*0.5);
 const double step=std::cos(2*angle);
 const double swing=-state.moving*std::sin(angle);
 auto& frame=plan.frame;
 frame.forward_speed=state.speed*length*settings.playback_rate;
 if(!std::isfinite(frame.forward_speed)) return false;
 auto& motion=frame.motion;
 motion.yaw_degrees=std::remainder(settings.heading_degrees,360.0);
 const auto heading=quaternion_from_euler_degrees(0,motion.yaw_degrees,0);
 const auto forward=rotate(heading,{0,0,1});
 const auto right=rotate(heading,{1,0,0});
 const Vec origin{settings.start_x,0,settings.start_z};
 const auto center=ik_add_scaled(origin,forward,state.distance*length);
 const double sway=-length*state.moving*gait_blend(0.04,0.018)*std::cos(angle);
 motion.translation=ik_add_scaled(center,right,sway);
 TerrainSurfaceSample ground;
 if(!sample_terrain_surface(terrain,center.x,center.z,ground)) return false;
 // Walk over the supporting leg. A runner compresses at midstance instead.
 const double compression=std::lerp(0.035,gait_blend(0.073-0.035*step,0.125+0.055*step),state.moving);
 motion.translation.y=ground.position.y+settings.contact.sole_clearance+radius-length*compression;

 auto& targets=plan.targets;
 double minimum_y=ground.position.y+settings.contact.sole_clearance+radius-0.42*length;
 for(std::size_t i=0;i<sides.size();++i) {
  const auto& side=sides[i];
  auto& foot=frame.feet[i];
  foot.joint=side.foot;
  const double offset=i==0?0.0:0.5;
  const double touchdown=std::floor(time-offset)+offset;
  const double progress=time-touchdown;
  const double stance=clock.at(touchdown).stance();
  const double start_distance=length*clock.anchor(touchdown);
  const double end_distance=length*clock.anchor(touchdown+1.0);
  foot.planted=progress<stance||start_distance==end_distance;
  const double u=foot.planted?0.0:(progress-stance)/(1.0-stance);
  // Compute anchors from the stride number, never from accumulated root deltas.
  // Cubic interpolation gives zero horizontal speed at lift-off and landing.
  const double blend=smooth(u);
  const double travel=std::lerp(start_distance,end_distance,blend);
  const double lateral=joints[side.foot].bind_position.x;
  const auto lane=ik_add_scaled(origin,right,lateral);
  const auto sole=ik_add_scaled(lane,forward,travel);
  if(!sample_terrain_surface(terrain,sole.x,sole.z,foot.ground)) return false;

  // Interpolate between the takeoff and landing planes. Sampling the
  // instantaneous normal in midair would snap the foot at grid boundaries.
  const auto from=ik_add_scaled(lane,forward,start_distance);
  TerrainSurfaceSample start,end;
  if(!place_foot_on_terrain(terrain,from.x,from.z,settings.contact,start)) return false;
  end=start;
  if(!foot.planted) {
   const auto to=ik_add_scaled(lane,forward,end_distance);
   if(!place_foot_on_terrain(terrain,to.x,to.z,settings.contact,end)) return false;
  }
  const double wave=std::sin(pi*u);
  const double lift=state.moving*gait_blend(walk.lift,run.lift)*length*wave*wave;
  foot.sole=sole;
  foot.sole.y=std::max(foot.ground.position.y+settings.contact.sole_clearance,
                       std::lerp(start.position.y,end.position.y,blend))+lift;
  const Vec normal=ik_add_scaled(start.normal,ik_sub(end.normal,start.normal),blend);
  // Toe down after push-off, then toe up before landing. The swing term
  // and its derivative vanish at both contacts.
  const double pitch=state.moving*gait_blend(0.45,0.85)*wave*wave*(0.38+std::cos(pi*u));
  const auto tilted=ik_add_scaled(normal,forward,pitch);
  const double n=ik_length(tilted);
  if(!std::isfinite(n)||n<=1.0e-8) return false;
  const Vec up{tilted.x/n,tilted.y/n,tilted.z/n};

  const auto& hip=joints[side.hip].bind_position;
  const auto& knee=joints[side.knee].bind_position;
  const auto& ankle=joints[side.ankle].bind_position;
  const double ankle_height=ik_length(ik_sub(ankle,joints[side.foot].bind_position));
  const double reach=0.995*(ik_length(ik_sub(hip,knee))+ik_length(ik_sub(knee,ankle)));
  plan.legs[i]={rotate(heading,hip),reach,ankle_height};
  const auto ankle_target=ik_add_scaled(foot.sole,up,radius+ankle_height);
  const double vertical=plan.legs[i].vertical(motion.translation,ankle_target);
  if(vertical<0.0) return false;
  // Smooth the switch to the reach limit to avoid a velocity discontinuity.
  const double ceiling=ankle_target.y+vertical-hip.y;
  const double band=0.03*length;
  const double overlap=std::max(0.0,band-std::abs(motion.translation.y-ceiling));
  motion.translation.y=std::min(motion.translation.y,ceiling)-overlap*overlap/(4.0*band);
  minimum_y=std::max(minimum_y,ankle_target.y+0.12*length-hip.y);
  targets[i]={side.foot,{},ik_add_scaled(foot.sole,up,radius),up};
 }
 if(motion.translation.y<minimum_y) return false;
 plan.minimum_y=minimum_y;
 plan.lean=state.moving*gait_blend(4.0,11.0);
 plan.twist=-gait_blend(5.0,9.0)*swing;
 plan.flex=std::lerp(10.0,gait_blend(walk.elbow_flex,run.elbow_flex),state.moving);
 plan.swing=gait_blend(walk.arm_swing,run.arm_swing)*swing;
 return true;
}
} // namespace

bool sample_locomotion(const procgen::CharacterRig& rig,const procgen::Terrain& terrain,
 const LocomotionSettings& settings,double seconds,LocomotionFrame& output) {
 return sample_locomotion(rig,terrain,settings,{},seconds,output);
}

bool sample_locomotion(const procgen::CharacterRig& rig,const procgen::Terrain& terrain,
 const LocomotionSettings& settings,const LocomotionTrack& track,double seconds,
 LocomotionFrame& output) {
 if(!valid(settings.gait)||!(settings.arm_clearance_degrees>=0&&settings.arm_clearance_degrees<=36)||
    !std::isfinite(seconds)||seconds<0.0||!std::isfinite(settings.playback_rate)||
    settings.playback_rate<=0.0||!std::isfinite(settings.heading_degrees)||
    !std::isfinite(settings.start_x)||!std::isfinite(settings.start_z)||
    rig.joints.empty()||rig.joints.size()>SkeletonPoseLimits{}.max_joints) return false;
 for(const auto& segment:track.segments)
  if(!valid(segment.target)||segment.steps==0) return false;
 const StrideClock clock{settings.gait,track.segments};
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
 const double time=seconds*settings.playback_rate;
 if(!std::isfinite(time)) return false;
 const Jump* active=nullptr;
 double ready=0;
 for(const auto& jump:track.jumps) {
  const double begin=jump.takeoff-detail::preparation_seconds;
  const double finish=jump.landing+detail::recovery_seconds;
  if(!std::isfinite(begin)||!std::isfinite(finish)||begin<ready||
     jump.landing<=jump.takeoff) return false;
  if(time>=begin&&time<=finish) active=&jump;
  ready=finish;
 }
 const auto ground=[&](double t,detail::PosePlan& result) {
  return ground_plan(rig,terrain,settings,clock,sides,length,t,result);
 };
 detail::PosePlan plan;
 if(!active||time<active->takeoff||time>=active->landing) {
  if(!ground(time,plan)) return false;
 }
 if(active) {
  detail::PosePlan start,end;
  if(!ground(active->takeoff,start)||!ground(active->landing,end)||
     !detail::apply_jump(terrain,settings,*active,time,length,start,end,plan)) return false;
 }
 auto& frame=plan.frame;
 const auto& motion=frame.motion;
 const auto heading=quaternion_from_euler_degrees(0,motion.yaw_degrees,0);
 const auto forward=rotate(heading,{0,0,1});
 std::vector<JointLocalRotation> rotations(joints.size());
 const double lean=plan.lean;
 rotations[spine].pitch_degrees=lean;
 rotations[chest].yaw_degrees=plan.twist;
 rotations[neck].pitch_degrees=-lean;
 rotations[neck].yaw_degrees=-rotations[chest].yaw_degrees;
 std::vector<LocalJointTransform> local;
 if(!detail::build_local_pose(rig,rotations,motion,local)) return false;
 for(std::size_t i=0;i<sides.size();++i) {
  const auto& side=sides[i];
  const double sign=i==0?-1.0:1.0;
  const auto hip=ik_add_scaled(motion.translation,rotate(heading,joints[side.hip].bind_position),1.0);
  plan.targets[i].knee_pole=ik_add_scaled(hip,forward,length);
  const double flex=plan.flex;
  swing_arm(local,side,sign,flex*0.5-lean-sign*plan.swing+plan.arm_bias,flex,settings.arm_clearance_degrees);
 }
 if(!detail::solve_leg_targets(rig,local,plan.targets,frame.pose)) return false;
 output=std::move(frame);
 return true;
}
} // namespace mtbx::character
