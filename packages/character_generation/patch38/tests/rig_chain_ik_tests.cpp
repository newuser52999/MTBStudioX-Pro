#include "mtbx/character/rig_chain_ik.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtbx::character;
namespace {
bool same(const mtbx::procgen::Vec3& a,const mtbx::procgen::Vec3& b) {
 return a.x==b.x&&a.y==b.y&&a.z==b.z;
}
}
int main() {
 RigChainIkInput input;
 input.joint_positions={{0.0,0.0,0.0},{1.0,0.0,0.0},{2.0,0.0,0.0},
                        {4.0,5.0,6.0},{7.0,8.0,9.0}};
 input.root_joint=0U;
 input.middle_joint=1U;
 input.end_joint=2U;
 input.target={1.0,1.0,0.0};
 input.pole={0.0,0.0,1.0};
 const auto original=input.joint_positions;
 const auto solved=solve_rig_chain_ik(input);
 if(!solved.success||solved.candidate_joint_positions.size()!=5U) return 1;
 if(!same(solved.candidate_joint_positions[0],original[0])||
    !same(solved.candidate_joint_positions[3],original[3])||
    !same(solved.candidate_joint_positions[4],original[4])) return 2;
 if(!same(input.joint_positions[1],original[1])||
    !same(input.joint_positions[2],original[2])) return 3;
 const auto d=[](const mtbx::procgen::Vec3& a,const mtbx::procgen::Vec3& b) {
  return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
 };
 if(std::abs(d(solved.candidate_joint_positions[0],solved.candidate_joint_positions[1])-1.0)>1.0e-9||
    std::abs(d(solved.candidate_joint_positions[1],solved.candidate_joint_positions[2])-1.0)>1.0e-9) return 4;
 auto bad=input; bad.end_joint=99U;
 if(solve_rig_chain_ik(bad).success) return 5;
 bad=input; bad.middle_joint=bad.root_joint;
 if(solve_rig_chain_ik(bad).success) return 6;
 bad=input; bad.joint_positions[4].x=std::numeric_limits<double>::quiet_NaN();
 if(solve_rig_chain_ik(bad).success) return 7;
 bad=input; bad.target.x=std::numeric_limits<double>::infinity();
 if(solve_rig_chain_ik(bad).success) return 8;
 auto unreachable=input; unreachable.target={9.0,0.0,0.0};
 const auto clamped=solve_rig_chain_ik(unreachable);
 if(!clamped.success||!clamped.chain_solution.target_clamped) return 9;
 std::cout<<"rig_chain_ik_tests passed\n";
 return EXIT_SUCCESS;
}
