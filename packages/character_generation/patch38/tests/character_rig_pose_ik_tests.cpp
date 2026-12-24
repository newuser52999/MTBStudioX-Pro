#include "mtbx/character/character_rig_pose_ik.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace mtbx::character;
namespace {
double distance(const procgen::Vec3& a,const procgen::Vec3& b) {
 return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
}
bool same(const procgen::Vec3& a,const procgen::Vec3& b) {
 return a.x==b.x&&a.y==b.y&&a.z==b.z;
}
}
int main() {
 procgen::CharacterRig rig;
 rig.joints.push_back({"upper",-1,{0.0,0.0,0.0}});
 rig.joints.push_back({"lower",0,{1.0,0.0,0.0}});
 rig.joints.push_back({"hand",1,{2.0,0.0,0.0}});
 rig.joints.push_back({"other",0,{0.0,0.0,2.0}});
 std::vector<JointLocalRotation> rotations(rig.joints.size());
 SkeletonRootMotion root;
 const auto original_rotations=rotations;
 const procgen::Vec3 target{1.0,1.0,0.0};
 const procgen::Vec3 pole{0.0,0.0,1.0};
 const auto solved=solve_character_rig_pose_ik(rig,rotations,root,0U,1U,2U,target,pole);
 if(!solved.success||solved.candidate_world_pose.size()!=4U) return 1;
 if(std::abs(distance(solved.candidate_world_pose[0].position,
                      solved.candidate_world_pose[1].position)-1.0)>1.0e-8||
    std::abs(distance(solved.candidate_world_pose[1].position,
                      solved.candidate_world_pose[2].position)-1.0)>1.0e-8) return 2;
 if(distance(solved.candidate_world_pose[2].position,target)>1.0e-8) return 3;
 if(!same(solved.candidate_world_pose[3].position,{0.0,0.0,2.0})) return 4;
 if(rotations.size()!=original_rotations.size()||
    rotations[0].pitch_degrees!=original_rotations[0].pitch_degrees) return 5;
 if(std::abs(solved.candidate_world_pose[0].rotation.z)<=1.0e-6&&
    std::abs(solved.candidate_world_pose[0].rotation.y)<=1.0e-6) return 6;
 auto bad=rig;
 bad.joints[2].parent=0;
 if(solve_character_rig_pose_ik(bad,rotations,root,0U,1U,2U,target,pole).success) return 7;
 bad=rig;
 bad.joints[1].parent=1;
 if(solve_character_rig_pose_ik(bad,rotations,root,0U,1U,2U,target,pole).success) return 8;
 auto wrong_rotations=rotations;
 wrong_rotations.pop_back();
 if(solve_character_rig_pose_ik(rig,wrong_rotations,root,0U,1U,2U,target,pole).success) return 9;
 const auto unreachable=solve_character_rig_pose_ik(
   rig,rotations,root,0U,1U,2U,{8.0,0.0,0.0},pole);
 if(!unreachable.success||!unreachable.chain_solution.target_clamped) return 10;
 root.translation={1.0,2.0,3.0};
 const auto moved=solve_character_rig_pose_ik(rig,rotations,root,0U,1U,2U,
     {2.0,3.0,3.0},{1.0,2.0,4.0});
 if(!moved.success||std::abs(distance(moved.candidate_world_pose[2].position,
                                      {2.0,3.0,3.0}))>1.0e-8) return 11;
 std::cout<<"character_rig_pose_ik_tests passed\n";
 return EXIT_SUCCESS;
}
