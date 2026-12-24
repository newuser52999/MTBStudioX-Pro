#include "mtbx/character/character_animation_qa.hpp"
#include <cstdlib>
#include <iostream>

using namespace mtbx::character;
namespace {
bool has(const AnimationQaReport& r,AnimationQaDefect d) {
 for(const auto& f:r.findings) if(f.defect==d) return true;
 return false;
}
CharacterMesh triangle() {
 CharacterMesh m;
 m.joint_count=1U;
 m.vertices={
  {{0.0,0.0,0.0},{0.0,0.0,1.0},0.0,0.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}},
  {{1.0,0.0,0.0},{0.0,0.0,1.0},1.0,0.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}},
  {{0.0,1.0,0.0},{0.0,0.0,1.0},0.0,1.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}}
 };
 m.indices={0U,1U,2U}; m.bounds.minimum={0.0,0.0,0.0};
 m.bounds.maximum={1.0,1.0,0.0}; return m;
}
}
int main() {
 const auto mesh=triangle();
 AnimationPoseSample a; a.frame_index=0U; a.joints.resize(1U);
 a.left_foot_vertex=0U; a.left_foot_in_contact=true;
 AnimationPoseSample b=a; b.frame_index=1U;
 std::vector<AnimationPoseSample> samples{a,b};
 auto report=evaluate_animation_sequence(mesh,samples);
 if(!report.valid||report.evaluated_samples!=2U) return 1;
 samples[1].joints[0].translation={0.1,0.0,0.0};
 AnimationQaLimits tight; tight.foot_lock_drift_tolerance=0.01;
 report=evaluate_animation_sequence(mesh,samples,tight);
 if(!has(report,AnimationQaDefect::FootLockDrift)) return 2;
 samples={a,b}; samples[0].ground_height=0.1;
 report=evaluate_animation_sequence(mesh,samples);
 if(!has(report,AnimationQaDefect::GroundPenetration)) return 3;
 samples={a,a};
 report=evaluate_animation_sequence(mesh,samples);
 if(!has(report,AnimationQaDefect::NonMonotonicFrames)) return 4;
 samples={a}; samples[0].left_foot_vertex=99U;
 report=evaluate_animation_sequence(mesh,samples);
 if(!has(report,AnimationQaDefect::InvalidSequence)) return 5;
 samples={a};
 samples[0].left_foot_vertex=static_cast<std::size_t>(-1);
 if(!has(evaluate_animation_sequence(mesh,samples),AnimationQaDefect::InvalidSequence)) return 7;
 AnimationQaLimits capped; capped.max_samples=1U;
 samples={a,b};
 report=evaluate_animation_sequence(mesh,samples,capped);
 if(!has(report,AnimationQaDefect::InvalidSequence)) return 6;
 std::cout<<"character_animation_qa_tests passed\n";
 return EXIT_SUCCESS;
}
