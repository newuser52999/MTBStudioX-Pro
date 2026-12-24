#include "mtbx/character/skeleton_pose.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtbx::character;
int main() {
 std::vector<LocalJointTransform> rig(4U);
 rig[0].parent_index=-1; rig[0].translation={1.0,0.0,0.0};
 rig[1].parent_index=0; rig[1].translation={1.0,0.0,0.0};
 rig[2].parent_index=1; rig[2].translation={0.0,1.0,0.0};
 rig[3].parent_index=0; rig[3].translation={0.0,0.0,2.0};
 const auto pose=evaluate_skeleton_pose(rig);
 if(!pose.success||pose.world.size()!=4U||pose.root_count!=1U) return 1;
 if(std::abs(pose.world[1].position.x-2.0)>1.0e-10||
    std::abs(pose.world[2].position.y-1.0)>1.0e-10||
    std::abs(pose.world[3].position.z-2.0)>1.0e-10) return 2;
 rig[0].rotation={0.0,0.0,std::sqrt(0.5),std::sqrt(0.5)};
 const auto rotated=evaluate_skeleton_pose(rig);
 if(!rotated.success||std::abs(rotated.world[1].position.y-1.0)>1.0e-9) return 3;
 rig[0].scale={2.0,2.0,2.0};
 const auto scaled=evaluate_skeleton_pose(rig);
 if(!scaled.success||std::abs(scaled.world[1].position.y-2.0)>1.0e-9) return 4;
 auto invalid=rig; invalid[1].parent_index=1;
 if(evaluate_skeleton_pose(invalid).success) return 5;
 invalid=rig; invalid[1].parent_index=99;
 if(evaluate_skeleton_pose(invalid).success) return 6;
 invalid=rig; invalid[2].rotation={0.0,0.0,0.0,2.0};
 if(evaluate_skeleton_pose(invalid).success) return 7;
 invalid=rig; invalid[1].translation.x=std::numeric_limits<double>::quiet_NaN();
 if(evaluate_skeleton_pose(invalid).success) return 8;
 invalid=rig; invalid[0].scale.y=0.0;
 if(evaluate_skeleton_pose(invalid).success) return 9;
 SkeletonPoseLimits capped; capped.max_joints=2U;
 if(evaluate_skeleton_pose(rig,capped).success) return 10;
 std::cout<<"skeleton_pose_tests passed\n";
 return EXIT_SUCCESS;
}
