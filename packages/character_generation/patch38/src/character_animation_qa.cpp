#include "mtbx/character/character_animation_qa.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
#include <limits>

namespace mtbx::character {
namespace {
bool finite(double value) noexcept { return std::isfinite(value); }
double horizontal_distance(const procgen::Vec3& a,const procgen::Vec3& b) noexcept {
 return std::hypot(a.x-b.x,a.z-b.z);
}
}
AnimationQaReport evaluate_animation_sequence(
 const CharacterMesh& mesh,const std::vector<AnimationPoseSample>& samples,
 const AnimationQaLimits& limits) {
 AnimationQaReport report;
 const auto add=[&](AnimationQaDefect defect,std::size_t sample,
                    std::size_t element,double value,double threshold) {
  report.findings.push_back({defect,sample,element,value,threshold});
 };
 if(samples.empty()||samples.size()>limits.max_samples||
    !finite(limits.ground_penetration_tolerance)||limits.ground_penetration_tolerance<0.0||
    !finite(limits.foot_lock_drift_tolerance)||limits.foot_lock_drift_tolerance<0.0) {
  add(AnimationQaDefect::InvalidSequence,0U,0U,static_cast<double>(samples.size()),
      static_cast<double>(limits.max_samples));
  return report;
 }
 std::vector<DeformationReport> evaluated;
 evaluated.reserve(samples.size());
 for(std::size_t i=0;i<samples.size();++i) {
  if(i>0U&&samples[i].frame_index<=samples[i-1U].frame_index) {
   add(AnimationQaDefect::NonMonotonicFrames,i,0U,
       static_cast<double>(samples[i].frame_index),
       static_cast<double>(samples[i-1U].frame_index+1U));
   return report;
  }
  if(!finite(samples[i].ground_height)) {
   add(AnimationQaDefect::InvalidSequence,i,0U,samples[i].ground_height,0.0);
   return report;
  }
  auto deformation=evaluate_character_deformation(mesh,samples[i].joints,limits.deformation);
  ++report.evaluated_samples;
  if(!deformation.valid) {
   ++report.deformation_failures;
   add(AnimationQaDefect::DeformationFailure,i,0U,
       static_cast<double>(deformation.findings.size()),0.0);
   evaluated.push_back(std::move(deformation));
   continue;
  }
  const auto check_foot=[&](std::size_t vertex,bool contact,std::size_t side) {
   if(vertex==static_cast<std::size_t>(-1)) return;
   if(vertex>=deformation.positions.size()) {
    add(AnimationQaDefect::InvalidSequence,i,side,
        static_cast<double>(vertex),static_cast<double>(deformation.positions.size()));
    return;
   }
   const double penetration=samples[i].ground_height-deformation.positions[vertex].y;
   if(penetration>limits.ground_penetration_tolerance) {
    ++report.ground_penetrations;
    add(AnimationQaDefect::GroundPenetration,i,vertex,penetration,
        limits.ground_penetration_tolerance);
   }
   if(i>0U&&contact) {
    const auto& previous_sample=samples[i-1U];
    const bool previous_contact=side==0U?previous_sample.left_foot_in_contact:
                                             previous_sample.right_foot_in_contact;
    const auto previous_vertex=side==0U?previous_sample.left_foot_vertex:
                                          previous_sample.right_foot_vertex;
    if(previous_contact&&previous_vertex==vertex&&evaluated.back().valid) {
     const double drift=horizontal_distance(deformation.positions[vertex],
                                            evaluated.back().positions[vertex]);
     report.maximum_foot_lock_drift=std::max(report.maximum_foot_lock_drift,drift);
     if(drift>limits.foot_lock_drift_tolerance) {
      ++report.foot_lock_violations;
      add(AnimationQaDefect::FootLockDrift,i,vertex,drift,
          limits.foot_lock_drift_tolerance);
     }
    }
   }
  };
  check_foot(samples[i].left_foot_vertex,samples[i].left_foot_in_contact,0U);
  check_foot(samples[i].right_foot_vertex,samples[i].right_foot_in_contact,1U);
  evaluated.push_back(std::move(deformation));
 }
 report.valid=report.findings.empty()&&report.evaluated_samples==samples.size();
 return report;
}
} // namespace mtbx::character
