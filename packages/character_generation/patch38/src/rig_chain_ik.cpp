#include "mtbx/character/rig_chain_ik.hpp"
#include <cmath>

namespace mtbx::character {
RigChainIkResult solve_rig_chain_ik(const RigChainIkInput& input) {
 RigChainIkResult result;
 const auto count=input.joint_positions.size();
 if(count==0U||input.root_joint>=count||input.middle_joint>=count||
    input.end_joint>=count||input.root_joint==input.middle_joint||
    input.root_joint==input.end_joint||input.middle_joint==input.end_joint) {
  result.detail="Rig IK requires three distinct joint indices within the supplied pose.";
  return result;
 }
 for(const auto& position:input.joint_positions) {
  if(!finite_ik_vec3(position)) {
   result.detail="Rig IK pose contains a non-finite joint position.";
   return result;
  }
 }
 TwoBoneIkInput chain;
 chain.root=input.joint_positions[input.root_joint];
 const auto mid=input.joint_positions[input.middle_joint];
 chain.upper_length=ik_length(ik_sub(mid,chain.root));
 chain.lower_length=ik_length(ik_sub(input.joint_positions[input.end_joint],mid));
 chain.target=input.target;
 chain.pole=input.pole;
 chain.minimum_reach_epsilon=input.minimum_reach_epsilon;
 if(!solve_two_bone_ik(chain,result.chain_solution)) {
  result.detail="Invalid or degenerate IK chain, target, pole or reach tolerance.";
  return result;
 }
 result.candidate_joint_positions=input.joint_positions;
 result.candidate_joint_positions[input.middle_joint]=result.chain_solution.middle;
 result.candidate_joint_positions[input.end_joint]=result.chain_solution.end;
 result.success=true;
 result.detail="Rig chain candidate generated; unrelated joints and source pose were preserved.";
 return result;
}
} // namespace mtbx::character
