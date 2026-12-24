#include "mtbx/character/character_deformation.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtbx::character;
namespace {
bool has(const DeformationReport& r,DeformationDefect d) {
 for(const auto& f:r.findings) if(f.defect==d) return true;
 return false;
}
}
int main() {
 CharacterMesh mesh;
 mesh.joint_count=1U;
 mesh.vertices={
  {{0.0,0.0,0.0},{0.0,0.0,1.0},0.0,0.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}},
  {{1.0,0.0,0.0},{0.0,0.0,1.0},1.0,0.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}},
  {{0.0,1.0,0.0},{0.0,0.0,1.0},0.0,1.0,{{0U,0U,0U,0U},{1.0,0.0,0.0,0.0}}}
 };
 mesh.indices={0U,1U,2U};
 mesh.bounds.minimum={0.0,0.0,0.0};
 mesh.bounds.maximum={1.0,1.0,0.0};
 JointPoseTransform identity;
 identity.bind_pivot={0.0,0.0,0.0};
 std::vector<JointPoseTransform> pose{identity};
 auto report=evaluate_character_deformation(mesh,pose);
 if(!report.valid||report.positions.size()!=3U||report.maximum_displacement>1.0e-12) return 1;
 pose[0].translation={2.0,0.0,0.0};
 report=evaluate_character_deformation(mesh,pose);
 if(!report.valid||std::abs(report.positions[0].x-2.0)>1.0e-12) return 2;
 pose[0]=identity;
 pose[0].rotation={0.0,0.0,std::sqrt(0.5),std::sqrt(0.5)};
 report=evaluate_character_deformation(mesh,pose);
 if(!report.valid||std::abs(report.positions[1].y-1.0)>1.0e-10) return 3;
 // Turning a character around also turns its surface normals.
 pose[0].rotation={0.0,1.0,0.0,0.0};
 if(!evaluate_character_deformation(mesh,pose).valid) return 10;
 auto folded=mesh;
 folded.joint_count=2;
 folded.vertices[1].skin.joints[0]=1;
 JointPoseTransform shift;
 shift.translation.x=-2.0;
 if(!has(evaluate_character_deformation(folded,{identity,shift}),
         DeformationDefect::InvertedTriangle)) return 11;
 pose[0]=identity;
 pose[0].scale={0.0,1.0,1.0};
 if(!has(evaluate_character_deformation(mesh,pose),DeformationDefect::InvalidInput)) return 4;
 pose[0]=identity;
 pose[0].rotation={0.0,0.0,0.0,2.0};
 if(!has(evaluate_character_deformation(mesh,pose),DeformationDefect::InvalidInput)) return 5;
 pose[0]=identity;
 DeformationLimits tight;
 tight.maximum_vertex_displacement=0.1;
 pose[0].translation={1.0,0.0,0.0};
 if(!has(evaluate_character_deformation(mesh,pose,tight),DeformationDefect::ExcessiveDisplacement)) return 6;
 pose[0]=identity;
 pose[0].scale={1.0e-11,1.0,1.0};
 if(!has(evaluate_character_deformation(mesh,pose),DeformationDefect::CollapsedTriangle)) return 7;
 pose[0]=identity;
 auto broken=mesh;
 broken.vertices[0].skin.weights[0]=std::numeric_limits<double>::quiet_NaN();
 if(!has(evaluate_character_deformation(broken,pose),DeformationDefect::InvalidInput)) return 8;
 DeformationLimits capped;
 capped.max_vertices=2U;
 if(!has(evaluate_character_deformation(mesh,pose,capped),DeformationDefect::InvalidInput)) return 9;
 std::cout<<"character_deformation_tests passed\n";
 return EXIT_SUCCESS;
}
