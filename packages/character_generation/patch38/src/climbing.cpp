#include "mtbx/character/climbing.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include "generated_pose.hpp"
#include "limb_targets.hpp"
#include <algorithm>
#include <numbers>
#include <string_view>
#include <utility>

namespace mtbx::character {
namespace {
using Vec=procgen::Vec3;
double ramp(double t,double a,double b) {
 const double u=std::clamp((t-a)/(b-a),0.0,1.0);
 return u*u*(3-2*u);
}
struct Key { double time,forward,height,angle; };
Key sample(std::initializer_list<Key> keys,double t) {
 Key a=*keys.begin();
 for(const auto& b:keys) {
  if(t<b.time) {
   const double u=ramp(t,a.time,b.time);
   return {t,std::lerp(a.forward,b.forward,u),std::lerp(a.height,b.height,u),
           std::lerp(a.angle,b.angle,u)};
  }
  a=b;
 }
 return a;
}
Quaternion blend(Quaternion a,Quaternion b,double u) {
 if(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w<0) b={-b.x,-b.y,-b.z,-b.w};
 return normalized({std::lerp(a.x,b.x,u),std::lerp(a.y,b.y,u),
                    std::lerp(a.z,b.z,u),std::lerp(a.w,b.w,u)});
}
}

bool sample_climb(const procgen::CharacterRig& rig,const ClimbPath& path,
                  double t,ClimbFrame& output) {
 const auto& joints=rig.joints;
 if(!std::isfinite(t)||t<0||t>1||!finite_vec3(path.origin)||
    !std::isfinite(path.distance)||!std::isfinite(path.rise)||
    !std::isfinite(path.heading_degrees)||joints.size()<22) return false;
 // Check the generated layout before using the arm and leg chain indices.
 constexpr std::array<std::string_view,22> names{
  "root","pelvis","spine","chest","neck","head",
  "left_shoulder","left_elbow","left_wrist","left_hand",
  "right_shoulder","right_elbow","right_wrist","right_hand",
  "left_hip","left_knee","left_ankle","left_foot",
  "right_hip","right_knee","right_ankle","right_foot"};
 for(std::size_t i=0;i<names.size();++i) {
  const int parent=(i==6||i==10)?3:(i==14||i==18)?1:static_cast<int>(i)-1;
  if(joints[i].name!=names[i]||joints[i].parent!=parent) return false;
 }
 const double length=joints[1].bind_position.y;
 if(!std::isfinite(length)||length<=1e-6) return false;
 const double d=path.distance/length,h=path.rise/length;
 if(d<0.31||d>0.56||h<1.05||h>1.55) return false;
 const double yaw=std::remainder(path.heading_degrees,360.0);
 const auto heading=quaternion_from_euler_degrees(0,yaw,0);
 // Use the regular idle pose for the free wrist and elbow directions.
 const procgen::Terrain floor{2,2,8,8,{0,0,0,0},{}};
 LocomotionFrame idle;
 if(!sample_locomotion(rig,floor,{Gait::Idle,4,4,yaw},0,idle)) return false;
 const auto& rest=idle.pose.world;
 const double shoe=foot_radius_ratio+FootContactSettings{}.sole_clearance/length;
 const double standing=rest[1].position.y/length;
 // Coordinates relative to the wall, in leg lengths. Lift clear of the
 // corner before advancing either sole across the edge.
 const Key hip=sample({{0,-d,standing,0},{.21,-.40,.86,16},{.31,-.42,.92,14},
  {.46,-.38,h-.13,20},{.56,-.29,h+.20,45},{.65,-.20,h+.41,61},
  {.73,-.06,h+.43,62},{.86,.32,h+.67,37},{1,.44,h+standing,0}},t);
 const auto point=[&](double x,double y,double z) {
  return ik_add_scaled(path.origin,rotate(heading,{x,y*length,(d+z)*length}),1);
 };
 ClimbFrame frame;
 frame.phase=t<.21?ClimbPhase::Reach:t<.31?ClimbPhase::Brace:
             t<.56?ClimbPhase::Pull:t<.86?ClimbPhase::Mantle:
             t<1?ClimbPhase::Stand:ClimbPhase::Complete;
 frame.motion={point(0,hip.height-1,hip.forward),0,yaw,0};
 std::vector<JointLocalRotation> rotations(joints.size());
 rotations[1].pitch_degrees=hip.angle;
 rotations[4].pitch_degrees=-hip.angle*.8;
 std::vector<LocalJointTransform> local;
 if(!detail::build_local_pose(rig,rotations,frame.motion,local)) return false;
 const auto base=evaluate_skeleton_pose(local);
 if(!base.success) return false;

 std::array<detail::LimbTarget,4> targets{};
 const double spread=ramp(t,0,.21)-ramp(t,.83,1);
 for(std::size_t i=0;i<2;++i) {
  const bool left=i==0;
  // Keep one hand locked until the leading foot lands on top.
  const double release_hand=left?.74:.65;
  const double hold=ramp(t,0,.21)-ramp(t,release_hand,.94);
  const double side=left?-1.0:1.0;
  const std::size_t shoulder=6+4*i,wrist=shoulder+2,hand=wrist+1;
  const auto origin=base.world[shoulder].position;
  const auto relative=[&](std::size_t j) {
   return ik_sub(rest[j].position,rest[shoulder].position);
  };
  const auto grip=multiply(heading,multiply(quaternion_from_euler_degrees(-90,0,0),
                                            quaternion_from_euler_degrees(0,0,-side*45)));
  const auto orientation=blend(rest[wrist].rotation,grip,hold);
  const auto offset=local[hand].translation;
  const auto palm=point(joints[shoulder].bind_position.x+side*.10*length,h+.08,left?.13:.09);
  const auto fixed=ik_sub(palm,rotate(grip,offset));
  const auto free=ik_add_scaled(origin,relative(wrist),1);
  auto pivot=ik_add_scaled(free,ik_sub(fixed,free),hold);
  const double arc=4*hold*(1-hold);
  pivot.y+=length*(.27+.18*hold)*arc;
  if(t<.21) pivot=ik_add_scaled(pivot,rotate(heading,{side*1.1,0,-1}),(left?.20+.135*hold:.20)*length*arc);
  const auto elbow=ik_add_scaled(relative(shoulder+1),rotate(heading,{side*.90,-.15,-.93}),hold*length);
  targets[2+i]={hand,ik_add_scaled(origin,elbow,1),ik_add_scaled(pivot,rotate(orientation,offset),1),{},orientation};
  if(t>=.21&&t<=release_hand) frame.hands[i]=Support::Ledge;

  const std::size_t foot=17+4*i;
  const double start=left?.31:.20,brace=left?.46:.31,release=left?.74:.46,land=left?.89:.73;
  const Key wall{brace,-foot_radius_ratio,h-(left?.21:.58),-90};
  const Key placed{land,.44,h+shoe,0};
  const Key shoe_pose=sample({{0,-d,shoe,0},{start,-d,shoe,0},wall,
   {release,wall.forward,wall.height,wall.angle},
   {left?.77:.59,-.18,h+(left?-.035:.03),-64},
   {left?.81:.65,-.13,h+.16,-16},placed},t);
  const double pitch=shoe_pose.angle*std::numbers::pi/180;
  const auto up=rotate(heading,{0,std::cos(pitch),std::sin(pitch)});
  const double lane=joints[foot].bind_position.x;
  const auto pole=point(lane+side*spread*length*1.6,hip.height,hip.forward+1-spread*.95);
  targets[i]={foot,pole,point(lane,shoe_pose.height,shoe_pose.forward),up};
  frame.feet[i]=t<=start?Support::Floor:t>=land?Support::Ledge:
                t>=brace&&t<=release?Support::Wall:Support::Free;
 }
 if(!detail::solve_limb_targets(rig,local,targets,frame.pose)) return false;
 output=std::move(frame);
 return true;
}
}
