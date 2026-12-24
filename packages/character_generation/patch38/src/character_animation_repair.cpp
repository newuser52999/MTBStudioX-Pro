#include "mtbx/character/character_animation_repair.hpp"
#include <algorithm>
#include <cmath>

namespace mtbx::character {
namespace {
bool finite_vec(const procgen::Vec3& v) noexcept {
 return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
procgen::Vec3 interpolate(const procgen::Vec3& a,const procgen::Vec3& b,double t) noexcept {
 return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};
}
double distance(const procgen::Vec3& a,const procgen::Vec3& b) noexcept {
 return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
}
}
AnimationRepairResult repair_isolated_translation_spikes(
 const std::vector<AnimationPoseSample>& samples,const AnimationRepairLimits& limits) {
 AnimationRepairResult result;
 if(samples.size()<3U||samples.size()>limits.max_samples||
    !std::isfinite(limits.translation_spike_threshold)||
    limits.translation_spike_threshold<=0.0) {
  result.detail="Repair requires at least three samples and a finite positive threshold within the sample cap.";
  return result;
 }
 const auto joint_count=samples.front().joints.size();
 if(joint_count==0U) {
  result.detail="Animation samples contain no joints.";
  return result;
 }
 for(std::size_t i=0;i<samples.size();++i) {
  if(samples[i].joints.size()!=joint_count||
     (i>0U&&samples[i].frame_index<=samples[i-1U].frame_index)) {
   result.detail="Animation sequence has inconsistent joint counts or non-monotonic frame indices.";
   return result;
  }
  for(const auto& joint:samples[i].joints) {
   if(!finite_vec(joint.translation)||!finite_vec(joint.bind_pivot)||
      !finite_vec(joint.scale)) {
    result.detail="Animation sequence contains non-finite translation, pivot or scale.";
    return result;
   }
  }
 }
 result.repaired_samples=samples;
 for(std::size_t i=1U;i+1U<samples.size();++i) {
  const auto frame_span=samples[i+1U].frame_index-samples[i-1U].frame_index;
  const auto frame_offset=samples[i].frame_index-samples[i-1U].frame_index;
  if(frame_span==0U) {
   result.repaired_samples.clear();
   result.detail="Animation frame interval is invalid.";
   return result;
  }
  const double t=static_cast<double>(frame_offset)/static_cast<double>(frame_span);
  for(std::size_t joint=0;joint<joint_count;++joint) {
   const auto expected=interpolate(samples[i-1U].joints[joint].translation,
                                   samples[i+1U].joints[joint].translation,t);
   const double deviation=distance(samples[i].joints[joint].translation,expected);
   if(!std::isfinite(deviation)) {
    result.repaired_samples.clear();
    result.detail="Translation spike comparison overflowed.";
    return result;
   }
   if(deviation>limits.translation_spike_threshold) {
    result.repaired_samples[i].joints[joint].translation=expected;
    ++result.repaired_joint_translations;
    if(result.repaired_sample_indices.empty()||
       result.repaired_sample_indices.back()!=i)
     result.repaired_sample_indices.push_back(i);
   }
  }
 }
 result.success=true;
 result.detail=result.repaired_joint_translations==0U
  ?"No isolated translation spikes exceeded the configured threshold."
  :"Isolated interior translation spikes were replaced by frame-time interpolation; all other pose data was preserved.";
 return result;
}
} // namespace mtbx::character
