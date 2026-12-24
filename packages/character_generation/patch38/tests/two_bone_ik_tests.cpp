#include "mtbx/character/two_bone_ik.hpp"
#include <limits>

using namespace mtbx::character;
int main() {
 TwoBoneIkInput input;
 input.target={1,1,0};
 input.pole={0,0,1};
 TwoBoneIkSolution solved;
 if(!solve_two_bone_ik(input,solved)||solved.target_clamped||solved.middle.z<=0||
    solved.end_effector_error>1.0e-9) return 1;
 input.target={4,0,0};
 if(!solve_two_bone_ik(input,solved)||!solved.target_clamped||
    solved.end_effector_error<1.9||solved.requested_distance!=4.0) return 2;
 input.target=input.root;
 if(!solve_two_bone_ik(input,solved)||!solved.target_clamped||
    solved.solved_distance!=input.minimum_reach_epsilon) return 3;
 input.pole=input.root;
 input.upper_length=2.0;
 input.lower_length=0.5;
 input.target={1,0,0};
 if(!solve_two_bone_ik(input,solved)||!solved.target_clamped||
    std::abs(ik_length(ik_sub(solved.middle,input.root))-2.0)>1.0e-8||
    std::abs(ik_length(ik_sub(solved.end,solved.middle))-0.5)>1.0e-8) return 4;
 input.target.x=solved.solved_distance;
 if(!solve_two_bone_ik(input,solved)||solved.target_clamped) return 5;
 for(double epsilon:{0.0,-1.0,0.5,std::numeric_limits<double>::infinity()}) {
  input.minimum_reach_epsilon=epsilon;
  if(solve_two_bone_ik(input,solved)||solved.end.x!=input.target.x) return 6;
 }
 return 0;
}
