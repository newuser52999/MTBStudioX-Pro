#pragma once
#include <array>
#include <cmath>
#include <cstddef>
namespace mtbx::character {
enum class HandPosePreset : unsigned char { Neutral, Relaxed, Fist, Grip, Point, Pinch };
enum class Finger : std::size_t { Thumb=0, Index, Middle, Ring, Little, Count };
struct FingerPose {
 std::array<double,3> flexion_degrees{{0.0,0.0,0.0}};
 double spread_degrees{0.0};
};
struct HandPose {
 std::array<FingerPose,static_cast<std::size_t>(Finger::Count)> fingers{};
 double wrist_pitch_degrees{0.0};
 double wrist_yaw_degrees{0.0};
 double wrist_roll_degrees{0.0};
 double thumb_opposition_degrees{0.0};
};
inline bool valid_hand_pose(const HandPose& pose) noexcept {
 constexpr double max_flexion=120.0, max_spread=40.0;
 if(!std::isfinite(pose.wrist_pitch_degrees)||!std::isfinite(pose.wrist_yaw_degrees)||
    !std::isfinite(pose.wrist_roll_degrees)||!std::isfinite(pose.thumb_opposition_degrees)||
    std::abs(pose.wrist_pitch_degrees)>90.0||std::abs(pose.wrist_yaw_degrees)>90.0||
    std::abs(pose.wrist_roll_degrees)>90.0||std::abs(pose.thumb_opposition_degrees)>80.0) return false;
 for(const auto& finger:pose.fingers) {
  if(!std::isfinite(finger.spread_degrees)||std::abs(finger.spread_degrees)>max_spread) return false;
  for(const double flexion:finger.flexion_degrees)
   if(!std::isfinite(flexion)||flexion<0.0||flexion>max_flexion) return false;
 }
 return true;
}
inline HandPose make_hand_pose(HandPosePreset preset) noexcept {
 HandPose pose{};
 auto set=[&pose](Finger finger,double a,double b,double c,double spread=0.0) {
  auto& value=pose.fingers[static_cast<std::size_t>(finger)];
  value.flexion_degrees={{a,b,c}}; value.spread_degrees=spread;
 };
 switch(preset) {
 case HandPosePreset::Neutral: break;
 case HandPosePreset::Relaxed:
  set(Finger::Thumb,12,18,12,8); set(Finger::Index,12,18,12,3);
  set(Finger::Middle,14,20,14,0); set(Finger::Ring,16,22,15,-2);
  set(Finger::Little,18,24,16,-5); pose.thumb_opposition_degrees=12; break;
 case HandPosePreset::Fist:
  set(Finger::Thumb,35,55,45,8); set(Finger::Index,75,95,80,0);
  set(Finger::Middle,80,100,85,0); set(Finger::Ring,80,100,85,0);
  set(Finger::Little,75,95,80,0); pose.thumb_opposition_degrees=58; break;
 case HandPosePreset::Grip:
  set(Finger::Thumb,28,48,38,10); set(Finger::Index,55,78,65,2);
  set(Finger::Middle,62,82,68,0); set(Finger::Ring,62,82,68,-2);
  set(Finger::Little,58,78,64,-4); pose.thumb_opposition_degrees=48; break;
 case HandPosePreset::Point:
  set(Finger::Thumb,35,55,42,12); set(Finger::Index,0,0,0,0);
  set(Finger::Middle,82,100,86,0); set(Finger::Ring,82,100,86,-2);
  set(Finger::Little,78,96,82,-4); pose.thumb_opposition_degrees=35; break;
 case HandPosePreset::Pinch:
  set(Finger::Thumb,18,42,32,22); set(Finger::Index,18,40,30,-12);
  set(Finger::Middle,48,70,55,4); set(Finger::Ring,52,74,58,0);
  set(Finger::Little,55,76,60,-4); pose.thumb_opposition_degrees=70; break;
 }
 return pose;
}
inline bool blend_hand_pose(const HandPose& from,const HandPose& to,double amount,
                            HandPose& output) noexcept {
 if(!valid_hand_pose(from)||!valid_hand_pose(to)||!std::isfinite(amount)||
    amount<0.0||amount>1.0) return false;
 HandPose candidate{};
 const auto blend=[amount](double a,double b) { return a+(b-a)*amount; };
 for(std::size_t i=0;i<candidate.fingers.size();++i) {
  for(std::size_t j=0;j<3U;++j)
   candidate.fingers[i].flexion_degrees[j]=blend(from.fingers[i].flexion_degrees[j],to.fingers[i].flexion_degrees[j]);
  candidate.fingers[i].spread_degrees=blend(from.fingers[i].spread_degrees,to.fingers[i].spread_degrees);
 }
 candidate.wrist_pitch_degrees=blend(from.wrist_pitch_degrees,to.wrist_pitch_degrees);
 candidate.wrist_yaw_degrees=blend(from.wrist_yaw_degrees,to.wrist_yaw_degrees);
 candidate.wrist_roll_degrees=blend(from.wrist_roll_degrees,to.wrist_roll_degrees);
 candidate.thumb_opposition_degrees=blend(from.thumb_opposition_degrees,to.thumb_opposition_degrees);
 if(!valid_hand_pose(candidate)) return false;
 output=candidate; return true;
}
} // namespace mtbx::character
