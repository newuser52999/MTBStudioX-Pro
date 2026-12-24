#include "mtbx/character/two_bone_ik.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtbx::character;
namespace {
double distance(const procgen::Vec3& a,const procgen::Vec3& b) {
 return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
}
}
int main() {
 TwoBoneIkInput input;
 input.root={0.0,0.0,0.0};
 input.mid={1.0,0.0,0.0};
 input.end={2.0,0.0,0.0};
 input.target={1.0,1.0,0.0};
 input.pole={0.0,0.0,1.0};
 const auto solved=solve_two_bone_ik(input);
 if(!solved.success||solved.target_clamped) return 1;
 if(std::abs(distance(solved.root,solved.mid)-1.0)>1.0e-9||
    std::abs(distance(solved.mid,solved.end)-1.0)>1.0e-9) return 2;
 if(std::abs(distance(solved.end,input.target))>1.0e-9) return 3;
 if(solved.mid.z<=0.0) return 4;
 auto far=input; far.target={4.0,0.0,0.0};
 const auto clamped=solve_two_bone_ik(far);
 if(!clamped.success||!clamped.target_clamped||clamped.end_effector_error<1.9) return 5;
 auto near=input; near.target={0.0,0.0,0.0};
 const auto near_result=solve_two_bone_ik(near);
 if(!near_result.success||!near_result.target_clamped) return 6;
 auto invalid=input; invalid.mid=invalid.root;
 if(solve_two_bone_ik(invalid).success) return 7;
 invalid=input; invalid.pole=invalid.root;
 if(!solve_two_bone_ik(invalid).success) return 8; // deterministic fallback bend plane
 invalid=input; invalid.target.x=std::numeric_limits<double>::quiet_NaN();
 if(solve_two_bone_ik(invalid).success) return 9;
 auto bad_epsilon=input; bad_epsilon.minimum_reach_epsilon=0.0;
 if(solve_two_bone_ik(bad_epsilon).success) return 10;
 auto unequal=input; unequal.mid={0.0,2.0,0.0}; unequal.end={0.0,2.5,0.0};
 unequal.target={1.0,0.0,0.0};
 const auto unequal_result=solve_two_bone_ik(unequal);
 if(!unequal_result.success||
    std::abs(distance(unequal_result.root,unequal_result.mid)-2.0)>1.0e-8||
    std::abs(distance(unequal_result.mid,unequal_result.end)-0.5)>1.0e-8) return 11;
 std::cout<<"two_bone_ik_tests passed\n";
 return EXIT_SUCCESS;
}
