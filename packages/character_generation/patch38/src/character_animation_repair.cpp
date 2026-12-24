#include "mtbx/character/character_animation_repair.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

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

namespace {
using Quaternion=std::array<double,4>;
bool valid_quaternion(const Quaternion& q) noexcept {
 double norm=0.0;
 for(const double value:q) {
  if(!std::isfinite(value)) return false;
  norm+=value*value;
 }
 return std::isfinite(norm)&&std::abs(norm-1.0)<=1.0e-5;
}
double quaternion_dot(const Quaternion& a,const Quaternion& b) noexcept {
 return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3];
}
Quaternion slerp_shortest(Quaternion a,Quaternion b,double t) noexcept {
 double cosine=quaternion_dot(a,b);
 if(cosine<0.0) {
  for(auto& value:b) value=-value;
  cosine=-cosine;
 }
 cosine=std::clamp(cosine,-1.0,1.0);
 Quaternion out{};
 if(cosine>0.9995) {
  double norm=0.0;
  for(std::size_t i=0;i<4U;++i) {
   out[i]=a[i]+t*(b[i]-a[i]);
   norm+=out[i]*out[i];
  }
  norm=std::sqrt(norm);
  if(norm>0.0) for(auto& value:out) value/=norm;
  return out;
 }
 const double angle=std::acos(cosine);
 const double sine=std::sin(angle);
 const double wa=std::sin((1.0-t)*angle)/sine;
 const double wb=std::sin(t*angle)/sine;
 for(std::size_t i=0;i<4U;++i) out[i]=wa*a[i]+wb*b[i];
 return out;
}
double quaternion_angle(const Quaternion& a,const Quaternion& b) noexcept {
 return 2.0*std::acos(std::clamp(std::abs(quaternion_dot(a,b)),0.0,1.0));
}
}
AnimationRepairResult repair_isolated_rotation_spikes(
 const std::vector<AnimationPoseSample>& samples,const AnimationRepairLimits& limits) {
 AnimationRepairResult result;
 if(samples.size()<3U||samples.size()>limits.max_samples||
    !std::isfinite(limits.rotation_spike_threshold_radians)||
    limits.rotation_spike_threshold_radians<=0.0||
    limits.rotation_spike_threshold_radians>3.14159265358979323846) {
  result.detail="Rotation repair requires at least three samples and a valid angular threshold in (0, pi].";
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
   if(!valid_quaternion(joint.rotation)) {
    result.detail="Animation sequence contains a non-finite or non-unit joint quaternion.";
    return result;
   }
  }
 }
 result.repaired_samples=samples;
 for(std::size_t i=1U;i+1U<samples.size();++i) {
  const auto span=samples[i+1U].frame_index-samples[i-1U].frame_index;
  const auto offset=samples[i].frame_index-samples[i-1U].frame_index;
  const double t=static_cast<double>(offset)/static_cast<double>(span);
  for(std::size_t joint=0;joint<joint_count;++joint) {
   const auto expected=slerp_shortest(samples[i-1U].joints[joint].rotation,
                                      samples[i+1U].joints[joint].rotation,t);
   const double deviation=quaternion_angle(samples[i].joints[joint].rotation,expected);
   if(!std::isfinite(deviation)) {
    result.repaired_samples.clear();
    result.detail="Quaternion angular deviation calculation failed.";
    return result;
   }
   if(deviation>limits.rotation_spike_threshold_radians) {
    result.repaired_samples[i].joints[joint].rotation=expected;
    ++result.repaired_joint_rotations;
    if(result.repaired_sample_indices.empty()||
       result.repaired_sample_indices.back()!=i)
     result.repaired_sample_indices.push_back(i);
   }
  }
 }
 result.success=true;
 result.detail=result.repaired_joint_rotations==0U
  ?"No isolated rotation spikes exceeded the configured angular threshold."
  :"Isolated interior quaternion rotation spikes were replaced by shortest-arc SLERP; all other pose data was preserved.";
 return result;
}

AnimationRepairResult repair_foot_lock_drift(
 const CharacterMesh& mesh,const std::vector<AnimationPoseSample>& samples,
 const AnimationRepairLimits& limits) {
 AnimationRepairResult result;
 if(samples.size()<2U||samples.size()>limits.max_samples||
    !std::isfinite(limits.foot_lock_drift_threshold)||
    limits.foot_lock_drift_threshold<0.0||
    !std::isfinite(limits.maximum_root_correction)||
    limits.maximum_root_correction<=0.0) {
  result.detail="Foot-lock repair requires at least two samples and valid bounded correction limits.";
  return result;
 }
 const auto joint_count=samples.front().joints.size();
 if(joint_count==0U) {
  result.detail="Foot-lock repair requires at least one joint.";
  return result;
 }
 for(std::size_t i=0;i<samples.size();++i) {
  if(samples[i].joints.size()!=joint_count||
     (i>0U&&samples[i].frame_index<=samples[i-1U].frame_index)) {
   result.detail="Foot-lock sequence has inconsistent joint counts or non-monotonic frame indices.";
   return result;
  }
  if((samples[i].left_foot_in_contact&&samples[i].left_foot_vertex>=mesh.vertices.size())||
     (samples[i].right_foot_in_contact&&samples[i].right_foot_vertex>=mesh.vertices.size())) {
   result.detail="Contact sample references a missing foot vertex.";
   return result;
  }
 }
 result.repaired_samples=samples;
 std::vector<DeformationReport> evaluated;
 evaluated.reserve(samples.size());
 for(const auto& sample:samples) {
  auto pose=evaluate_character_deformation(mesh,sample.joints);
  if(!pose.valid) {
   result.repaired_samples.clear();
   result.detail="Foot-lock repair rejected a sample that failed deformation validation.";
   return result;
  }
  evaluated.push_back(std::move(pose));
 }
 for(std::size_t i=1U;i<samples.size();++i) {
  procgen::Vec3 correction{};
  std::size_t anchors=0U;
  const auto collect=[&](bool active,std::size_t vertex,std::size_t previous_vertex) {
   if(!active) return;
   const auto& current=evaluated[i].positions[vertex];
   const auto& previous=evaluated[i-1U].positions[previous_vertex];
   correction.x+=previous.x-current.x;
   correction.z+=previous.z-current.z;
   ++anchors;
  };
  if(samples[i].left_foot_in_contact&&samples[i-1U].left_foot_in_contact&&
     samples[i].left_foot_vertex==samples[i-1U].left_foot_vertex)
   collect(true,samples[i].left_foot_vertex,samples[i-1U].left_foot_vertex);
  if(samples[i].right_foot_in_contact&&samples[i-1U].right_foot_in_contact&&
     samples[i].right_foot_vertex==samples[i-1U].right_foot_vertex)
   collect(true,samples[i].right_foot_vertex,samples[i-1U].right_foot_vertex);
  if(anchors==0U) continue;
  correction.x/=static_cast<double>(anchors);
  correction.z/=static_cast<double>(anchors);
  const double magnitude=std::hypot(correction.x,correction.z);
  if(!std::isfinite(magnitude)||magnitude>limits.maximum_root_correction) {
   result.repaired_samples.clear();
   result.detail="Required foot-lock correction exceeds the configured safety bound.";
   return result;
  }
  if(magnitude<=limits.foot_lock_drift_threshold) continue;
  // Translation is a global offset in this evaluator: applying the same
  // correction to every joint moves the entire skinned character coherently.
  for(auto& joint:result.repaired_samples[i].joints) {
   joint.translation.x+=correction.x;
   joint.translation.z+=correction.z;
   if(!finite_vec(joint.translation)) {
    result.repaired_samples.clear();
    result.detail="Foot-lock correction produced a non-finite joint translation.";
    return result;
   }
  }
  ++result.foot_lock_corrected_samples;
  evaluated[i]=evaluate_character_deformation(mesh,result.repaired_samples[i].joints);
  if(!evaluated[i].valid) {
   result.repaired_samples.clear();
   result.detail="Corrected sample failed deformation validation.";
   return result;
  }
  const auto residual=[&](bool active,std::size_t vertex,std::size_t previous_vertex) {
   if(!active) return 0.0;
   return std::hypot(evaluated[i].positions[vertex].x-evaluated[i-1U].positions[previous_vertex].x,
                     evaluated[i].positions[vertex].z-evaluated[i-1U].positions[previous_vertex].z);
  };
  double maximum_residual=0.0;
  if(samples[i].left_foot_in_contact&&samples[i-1U].left_foot_in_contact&&
     samples[i].left_foot_vertex==samples[i-1U].left_foot_vertex)
   maximum_residual=std::max(maximum_residual,residual(true,samples[i].left_foot_vertex,
                                                        samples[i-1U].left_foot_vertex));
  if(samples[i].right_foot_in_contact&&samples[i-1U].right_foot_in_contact&&
     samples[i].right_foot_vertex==samples[i-1U].right_foot_vertex)
   maximum_residual=std::max(maximum_residual,residual(true,samples[i].right_foot_vertex,
                                                        samples[i-1U].right_foot_vertex));
  if(!std::isfinite(maximum_residual)||
     maximum_residual>limits.foot_lock_drift_threshold) {
   result.repaired_samples.clear();
   result.detail="Multiple contact anchors disagree; candidate rejected rather than distorting the gait.";
   return result;
  }
 }
 result.success=true;
 result.detail=result.foot_lock_corrected_samples==0U
  ?"No persistent contact drift exceeded the configured threshold."
  :"Bounded global translation corrections were applied to contact samples; run animation QA before approval.";
 return result;
}

AnimationRepairResult repair_ground_penetration(
 const CharacterMesh& mesh,const std::vector<AnimationPoseSample>& samples,
 const AnimationRepairLimits& limits) {
 AnimationRepairResult result;
 if(samples.empty()||samples.size()>limits.max_samples||
    !std::isfinite(limits.ground_penetration_tolerance)||
    limits.ground_penetration_tolerance<0.0||
    !std::isfinite(limits.maximum_vertical_correction)||
    limits.maximum_vertical_correction<=0.0) {
  result.detail="Ground repair requires a non-empty bounded sequence and valid correction limits.";
  return result;
 }
 const auto joint_count=samples.front().joints.size();
 if(joint_count==0U) {
  result.detail="Ground repair requires at least one joint.";
  return result;
 }
 for(std::size_t i=0;i<samples.size();++i) {
  const auto& sample=samples[i];
  if(sample.joints.size()!=joint_count||
     (i>0U&&sample.frame_index<=samples[i-1U].frame_index)||
     !std::isfinite(sample.ground_height)) {
   result.detail="Ground repair rejected inconsistent joints, invalid frame ordering or non-finite ground height.";
   return result;
  }
  if((sample.left_foot_in_contact&&sample.left_foot_vertex>=mesh.vertices.size())||
     (sample.right_foot_in_contact&&sample.right_foot_vertex>=mesh.vertices.size())) {
   result.detail="Ground repair rejected an invalid contact foot vertex.";
   return result;
  }
 }
 result.repaired_samples=samples;
 for(std::size_t i=0;i<samples.size();++i) {
  const auto& sample=samples[i];
  auto deformation=evaluate_character_deformation(mesh,sample.joints);
  if(!deformation.valid) {
   result.repaired_samples.clear();
   result.detail="Ground repair rejected a sample that failed deformation validation.";
   return result;
  }
  double required_lift=0.0;
  bool has_contact=false;
  const auto inspect=[&](bool contact,std::size_t vertex) {
   if(!contact) return;
   has_contact=true;
   const double penetration=sample.ground_height-deformation.positions[vertex].y;
   if(std::isfinite(penetration))
    required_lift=std::max(required_lift,penetration-limits.ground_penetration_tolerance);
   else
    required_lift=std::numeric_limits<double>::infinity();
  };
  inspect(sample.left_foot_in_contact,sample.left_foot_vertex);
  inspect(sample.right_foot_in_contact,sample.right_foot_vertex);
  if(!has_contact) continue;
  if(!std::isfinite(required_lift)) {
   result.repaired_samples.clear();
   result.detail="Ground penetration measurement is non-finite.";
   return result;
  }
  if(required_lift<=0.0) continue;
  if(required_lift>limits.maximum_vertical_correction) {
   result.repaired_samples.clear();
   result.detail="Required vertical correction exceeds the configured safety bound.";
   return result;
  }
  // Round toward the permitted side of the QA threshold, within the cap.
  required_lift=std::nextafter(required_lift,limits.maximum_vertical_correction);
  for(auto& joint:result.repaired_samples[i].joints) {
   joint.translation.y+=required_lift;
   if(!finite_vec(joint.translation)) {
    result.repaired_samples.clear();
    result.detail="Ground correction produced a non-finite joint translation.";
    return result;
   }
  }
  const auto corrected=evaluate_character_deformation(mesh,result.repaired_samples[i].joints);
  if(!corrected.valid) {
   result.repaired_samples.clear();
   result.detail="Corrected sample failed deformation validation.";
   return result;
  }
  const auto remains_below=[&](bool contact,std::size_t vertex) {
   return contact&&corrected.positions[vertex].y<
      sample.ground_height-limits.ground_penetration_tolerance-1.0e-9;
  };
  if(remains_below(sample.left_foot_in_contact,sample.left_foot_vertex)||
     remains_below(sample.right_foot_in_contact,sample.right_foot_vertex)) {
   result.repaired_samples.clear();
   result.detail="Corrected contact foot remains below the ground tolerance.";
   return result;
  }
  ++result.foot_lock_corrected_samples;
  result.repaired_sample_indices.push_back(i);
 }
 result.success=true;
 result.detail=result.foot_lock_corrected_samples==0U
  ?"No planted contact foot penetrated the supplied ground plane beyond tolerance."
  :"Bounded vertical offsets corrected contact-foot penetration; review full-body motion and run animation QA before approval.";
 return result;
}
} // namespace mtbx::character
