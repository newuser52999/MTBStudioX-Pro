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
 std::cout<<"character_animation_repair_tests passed\n";
 return EXIT_SUCCESS;
}
