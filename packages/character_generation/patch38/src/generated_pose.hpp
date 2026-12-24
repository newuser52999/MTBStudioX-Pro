#pragma once
#include "mtbx/character/skeleton_pose.hpp"

namespace mtbx::character::detail {
bool build_local_pose(const procgen::CharacterRig&,const std::vector<JointLocalRotation>&,
                      const SkeletonRootMotion&,std::vector<LocalJointTransform>&);
}
