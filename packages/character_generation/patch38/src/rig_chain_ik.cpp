#include "mtbx/character/rig_chain_ik.hpp"
#include <cmath>

namespace mtbx::character {
namespace {
bool finite_vec(const procgen::Vec3& v) noexcept {
 return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
}
RigChainIkResult solve_rig_chain_ik(const RigChainIkInput& input) {
 RigChainIkResult result;
 const auto count=input.joint_positions.size();
 if(count==0U||input.root_joint>=count||input.middle_joint>=count||
    input.end_joint>=count||input.root_joint==input.middle_joint||
    input.root_joint==input.end_joint||input.middle_joint==input.end_joint) {
  result.detail="Rig IK requires three distinct joint indices within the supplied pose.";
  return result;
 }
 if(!finite_vec(input.target)||!finite_vec(input.pole)) {
  result.detail="Rig IK target and pole must be finite.";
  return result;
 }
 for(const auto& position:input.joint_positions) {
  if(!finite_vec(position)) {
   result.detail="Rig IK pose contains a non-finite joint position.";
   return result;
  }
 }
 TwoBoneIkInput chain;
 chain.root=input.joint_positions[input.root_joint];
 chain.mid=input.joint_positions[input.middle_joint];
 chain.end=input.joint_positions[input.end_joint];
 chain.target=input.target;
 chain.pole=input.pole;
 chain.minimum_reach_epsilon=input.minimum_reach_epsilon;
 result.chain_solution=solve_two_bone_ik(chain);
 if(!result.chain_solution.success) {
  result.detail="Rig IK chain solve failed: "+result.chain_solution.detail;
  return result;
 }
 result.candidate_joint_positions=input.joint_positions;
 result.candidate_joint_positions[input.root_joint]=result.chain_solution.root;
 result.candidate_joint_positions[input.middle_joint]=result.chain_solution.mid;
 result.candidate_joint_positions[input.end_joint]=result.chain_solution.end;
 result.success=true;
 result.detail="Rig chain candidate generated; unrelated joints and source pose were preserved.";
 return result;
}
} // namespace mtbx::character
