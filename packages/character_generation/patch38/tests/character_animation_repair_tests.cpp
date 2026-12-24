#include "mtbx/character/character_animation_repair.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtbx::character;
namespace {
AnimationPoseSample sample(std::uint64_t frame,double x) {
 AnimationPoseSample s;
 s.frame_index=frame;
 JointPoseTransform joint;
 joint.translation={x,0.0,0.0};
 s.joints.push_back(joint);
 s.ground_height=0.0;
 s.left_foot_vertex=7U;
 s.left_foot_in_contact=(frame==0U||frame==2U);
 return s;
}
}
int main() {
 std::vector<AnimationPoseSample> clean{sample(0U,0.0),sample(1U,1.0),sample(2U,2.0)};
 auto unchanged=repair_isolated_translation_spikes(clean);
 if(!unchanged.success||unchanged.repaired_joint_translations!=0U) return 1;
 std::vector<AnimationPoseSample> spike{sample(0U,0.0),sample(1U,5.0),sample(2U,2.0)};
 const auto original=spike;
 auto repaired=repair_isolated_translation_spikes(spike);
 if(!repaired.success||repaired.repaired_joint_translations!=1U||
    repaired.repaired_samples[1].joints[0].translation.x!=1.0) return 2;
 if(spike[1].joints[0].translation.x!=5.0) return 3;
 if(repaired.repaired_samples[0].frame_index!=original[0].frame_index||
    repaired.repaired_samples[2].joints[0].translation.x!=original[2].joints[0].translation.x) return 4;
 if(repaired.repaired_samples[1].joints[0].rotation!=original[1].joints[0].rotation||
    repaired.repaired_samples[1].left_foot_in_contact!=original[1].left_foot_in_contact||
    repaired.repaired_samples[1].left_foot_vertex!=original[1].left_foot_vertex) return 5;
 std::vector<AnimationPoseSample> irregular{sample(0U,0.0),sample(2U,5.0),sample(6U,6.0)};
 repaired=repair_isolated_translation_spikes(irregular);
 if(!repaired.success||std::abs(repaired.repaired_samples[1].joints[0].translation.x-2.0)>1.0e-12) return 6;
 auto bad=spike; bad[1].frame_index=0U;
 if(repair_isolated_translation_spikes(bad).success) return 7;
 bad=spike; bad[1].joints[0].translation.x=std::numeric_limits<double>::quiet_NaN();
 if(repair_isolated_translation_spikes(bad).success) return 8;
 AnimationRepairLimits strict; strict.translation_spike_threshold=10.0;
 repaired=repair_isolated_translation_spikes(spike,strict);
 if(!repaired.success||repaired.repaired_joint_translations!=0U) return 9;
 AnimationRepairLimits capped; capped.max_samples=2U;
 if(repair_isolated_translation_spikes(spike,capped).success) return 10;

 std::vector<AnimationPoseSample> rotation_spike{
  sample(0U,0.0),sample(1U,1.0),sample(2U,2.0)};
 rotation_spike[1].joints[0].rotation={0.0,0.0,1.0,0.0};
 const auto original_rotation=rotation_spike[1].joints[0].rotation;
 auto rotation_fixed=repair_isolated_rotation_spikes(rotation_spike);
 if(!rotation_fixed.success||rotation_fixed.repaired_joint_rotations!=1U) return 11;
 if(std::abs(rotation_fixed.repaired_samples[1].joints[0].rotation[2])>1.0e-12||
    std::abs(rotation_fixed.repaired_samples[1].joints[0].rotation[3]-1.0)>1.0e-12) return 12;
 if(rotation_spike[1].joints[0].rotation!=original_rotation) return 13;
 if(rotation_fixed.repaired_samples[1].joints[0].translation.x!=1.0||
    rotation_fixed.repaired_samples[1].left_foot_in_contact!=rotation_spike[1].left_foot_in_contact) return 14;
 auto sign_equivalent=std::vector<AnimationPoseSample>{
  sample(0U,0.0),sample(1U,1.0),sample(2U,2.0)};
 sign_equivalent[0].joints[0].rotation={0.0,0.0,0.0,1.0};
 sign_equivalent[1].joints[0].rotation={0.0,0.0,0.0,-1.0};
 sign_equivalent[2].joints[0].rotation={0.0,0.0,0.0,1.0};
 rotation_fixed=repair_isolated_rotation_spikes(sign_equivalent);
 if(!rotation_fixed.success||rotation_fixed.repaired_joint_rotations!=0U) return 15;
 auto invalid_rotation=rotation_spike;
 invalid_rotation[1].joints[0].rotation={0.0,0.0,0.0,2.0};
 if(repair_isolated_rotation_spikes(invalid_rotation).success) return 16;
 AnimationRepairLimits invalid_angle;
 invalid_angle.rotation_spike_threshold_radians=4.0;
 if(repair_isolated_rotation_spikes(rotation_spike,invalid_angle).success) return 17;

 CharacterMesh foot_mesh;
 foot_mesh.joint_count=1U;
 foot_mesh.vertices={
  {{0.0,0.0,0.0},{0.0,0.0,1.0},0.0,0.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}},
  {{1.0,0.0,0.0},{0.0,0.0,1.0},1.0,0.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}},
  {{0.0,1.0,0.0},{0.0,0.0,1.0},0.0,1.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}}
 };
 foot_mesh.indices={0U,1U,2U};
 foot_mesh.bounds.minimum={0.0,0.0,0.0};
 foot_mesh.bounds.maximum={1.0,1.0,0.0};
 AnimationPoseSample planted_a;
 planted_a.frame_index=0U; planted_a.joints.resize(1U);
 planted_a.left_foot_vertex=0U; planted_a.left_foot_in_contact=true;
 AnimationPoseSample planted_b=planted_a;
 planted_b.frame_index=1U;
 planted_b.joints[0].translation={0.1,0.0,0.0};
 std::vector<AnimationPoseSample> planted{planted_a,planted_b};
 const auto foot_repair=repair_foot_lock_drift(foot_mesh,planted);
 if(!foot_repair.success||foot_repair.foot_lock_corrected_samples!=1U) return 18;
 if(std::abs(foot_repair.repaired_samples[1].joints[0].translation.x)>1.0e-10) return 19;
 if(std::abs(planted[1].joints[0].translation.x-0.1)>1.0e-12) return 20;
 const auto foot_qa=evaluate_animation_sequence(foot_mesh,foot_repair.repaired_samples);
 if(!foot_qa.valid||foot_qa.foot_lock_violations!=0U) return 21;
 AnimationRepairLimits tiny_correction;
 tiny_correction.maximum_root_correction=0.05;
 if(repair_foot_lock_drift(foot_mesh,planted,tiny_correction).success) return 22;
 auto invalid_contact=planted;
 invalid_contact[1].left_foot_vertex=999U;
 if(repair_foot_lock_drift(foot_mesh,invalid_contact).success) return 23;
 auto contact_released=planted;
 contact_released[0].left_foot_in_contact=false;
 const auto no_lock=repair_foot_lock_drift(foot_mesh,contact_released);
 if(!no_lock.success||no_lock.foot_lock_corrected_samples!=0U) return 24;

 auto third=planted_b;
 third.frame_index=2U;
 third.joints[0].translation.x=0.2;
 const auto sequence=repair_foot_lock_drift(foot_mesh,{planted_a,planted_b,third});
 if(!sequence.success||sequence.foot_lock_corrected_samples!=2U||
    std::abs(sequence.repaired_samples[2].joints[0].translation.x)>1.0e-10) return 32;
 // Equal and opposite drift cannot be repaired by translating the root.
 auto dual=planted;
 for(auto& frame:dual) {
  frame.right_foot_in_contact=true;
  frame.right_foot_vertex=1U;
 }
 dual[1].joints[0].translation.x=-0.1;
 dual[1].joints[0].scale.x=1.2;
 if(repair_foot_lock_drift(foot_mesh,dual).success) return 33;
 auto penetrating=planted;
 penetrating[0].joints[0].translation.y=-0.1;
 penetrating[0].ground_height=0.0;
 const auto ground_repair=repair_ground_penetration(foot_mesh,penetrating);
 if(!ground_repair.success||ground_repair.foot_lock_corrected_samples!=1U) return 25;
 const auto& corrected=ground_repair.repaired_samples[0];
 const double lift=corrected.joints[0].translation.y-penetrating[0].joints[0].translation.y;
 if(std::abs(lift-0.095)>1.0e-10||!evaluate_animation_sequence(foot_mesh,{corrected}).valid) return 26;
 if(std::abs(penetrating[0].joints[0].translation.y+0.1)>1.0e-12) return 27;
 const auto ground_deform=evaluate_character_deformation(
  foot_mesh,ground_repair.repaired_samples[0].joints);
 if(!ground_deform.valid||
    ground_deform.positions[ground_repair.repaired_samples[0].left_foot_vertex].y<
      -0.005000001) return 28;
 AnimationRepairLimits vertical_cap;
 vertical_cap.maximum_vertical_correction=0.05;
 if(repair_ground_penetration(foot_mesh,penetrating,vertical_cap).success) return 29;
 auto invalid_ground=penetrating;
 invalid_ground[0].ground_height=std::numeric_limits<double>::quiet_NaN();
 if(repair_ground_penetration(foot_mesh,invalid_ground).success) return 30;
 auto no_contact_ground=penetrating;
 no_contact_ground[0].left_foot_in_contact=false;
 no_contact_ground[0].right_foot_in_contact=false;
 const auto no_ground_change=repair_ground_penetration(foot_mesh,no_contact_ground);
 if(!no_ground_change.success||no_ground_change.foot_lock_corrected_samples!=0U) return 31;
 std::cout<<"character_animation_repair_tests passed\n";
 return EXIT_SUCCESS;
}
