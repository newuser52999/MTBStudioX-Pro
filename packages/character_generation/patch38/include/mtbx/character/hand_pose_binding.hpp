#pragma once
#include "mtbx/character/hand_pose.hpp"
#include "mtbx/procgen/generation.hpp"
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>
namespace mtbx::character {
enum class HandSide : unsigned char { Left, Right };
struct JointLocalRotation {
 double pitch_degrees{0.0};
 double yaw_degrees{0.0};
 double roll_degrees{0.0};
};
inline bool bind_hand_pose(const procgen::CharacterRig& rig,HandSide side,
                           const HandPose& pose,
                           std::vector<JointLocalRotation>& output) {
 if(!valid_hand_pose(pose)||rig.joints.empty()||
    (side!=HandSide::Left&&side!=HandSide::Right)) return false;
 const std::string prefix=side==HandSide::Left?"left_":"right_";
 const auto find_unique_joint=[&](const std::string& name)->std::size_t {
  std::size_t found=rig.joints.size();
  for(std::size_t i=0;i<rig.joints.size();++i) {
   if(rig.joints[i].name!=name) continue;
   if(found!=rig.joints.size()) return rig.joints.size();
   found=i;
  }
  return found;
 };
 const std::size_t elbow=find_unique_joint(prefix+"elbow");
 const std::size_t wrist=find_unique_joint(prefix+"wrist");
 const std::size_t hand=find_unique_joint(prefix+"hand");
 if(elbow>=rig.joints.size()||wrist>=rig.joints.size()||hand>=rig.joints.size()||
    rig.joints[wrist].parent!=static_cast<std::int32_t>(elbow)||
    rig.joints[hand].parent!=static_cast<std::int32_t>(wrist)) return false;
 std::vector<JointLocalRotation> candidate(rig.joints.size());
 const double mirror=side==HandSide::Left?-1.0:1.0;
 candidate[wrist].pitch_degrees=pose.wrist_pitch_degrees;
 candidate[wrist].yaw_degrees=pose.wrist_yaw_degrees*mirror;
 candidate[wrist].roll_degrees=pose.wrist_roll_degrees*mirror;
 constexpr const char* names[]={"thumb","index","middle","ring","little"};
 for(std::size_t finger=0;finger<5U;++finger) {
  std::size_t parent=hand;
  for(std::size_t segment=0;segment<3U;++segment) {
   const std::string joint_name=prefix+names[finger]+"_"+std::to_string(segment+1U);
   const std::size_t index=find_unique_joint(joint_name);
   if(index>=rig.joints.size()||
      rig.joints[index].parent!=static_cast<std::int32_t>(parent)) return false;
   const auto& values=pose.fingers[finger];
   candidate[index].pitch_degrees=values.flexion_degrees[segment];
   if(segment==0U) candidate[index].roll_degrees=values.spread_degrees*mirror;
   if(finger==static_cast<std::size_t>(Finger::Thumb)&&segment==0U)
    candidate[index].yaw_degrees=pose.thumb_opposition_degrees*mirror;
   parent=index;
  }
 }
 output.swap(candidate);
 return true;
}
} // namespace mtbx::character
