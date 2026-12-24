#include "mtbx/character/character_deformation.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace mtbx::character {
namespace {
bool finite(double v) noexcept { return std::isfinite(v); }
bool finite_vec(const procgen::Vec3& v) noexcept {
 return finite(v.x)&&finite(v.y)&&finite(v.z);
}
procgen::Vec3 rotate(const std::array<double,4>& q,const procgen::Vec3& v) noexcept {
 const procgen::Vec3 u{q[0],q[1],q[2]};
 const double dot=u.x*v.x+u.y*v.y+u.z*v.z;
 const double uu=u.x*u.x+u.y*u.y+u.z*u.z;
 const procgen::Vec3 cross{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
 return {2.0*dot*u.x+(q[3]*q[3]-uu)*v.x+2.0*q[3]*cross.x,
         2.0*dot*u.y+(q[3]*q[3]-uu)*v.y+2.0*q[3]*cross.y,
         2.0*dot*u.z+(q[3]*q[3]-uu)*v.z+2.0*q[3]*cross.z};
}
procgen::Vec3 add(const procgen::Vec3& a,const procgen::Vec3& b) noexcept {
 return {a.x+b.x,a.y+b.y,a.z+b.z};
}
procgen::Vec3 subtract(const procgen::Vec3& a,const procgen::Vec3& b) noexcept {
 return {a.x-b.x,a.y-b.y,a.z-b.z};
}
procgen::Vec3 multiply(const procgen::Vec3& a,double s) noexcept {
 return {a.x*s,a.y*s,a.z*s};
}
procgen::Vec3 cross(const procgen::Vec3& a,const procgen::Vec3& b) noexcept {
 return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
double dot(const procgen::Vec3& a,const procgen::Vec3& b) noexcept {
 return a.x*b.x+a.y*b.y+a.z*b.z;
}
}
DeformationReport evaluate_character_deformation(
 const CharacterMesh& mesh,const std::vector<JointPoseTransform>& pose,
 const DeformationLimits& limits) {
 DeformationReport report;
 const auto fail=[&](DeformationDefect defect,std::size_t index,const char* detail) {
  report.findings.push_back({defect,index,detail});
 };
 if(mesh.vertices.empty()||mesh.indices.empty()||mesh.indices.size()%3U!=0U||
    mesh.vertices.size()>limits.max_vertices||mesh.indices.size()/3U>limits.max_triangles||
    mesh.joint_count==0U||pose.size()!=mesh.joint_count||
    !finite(limits.minimum_triangle_area)||limits.minimum_triangle_area<=0.0||
    !finite(limits.maximum_vertex_displacement)||limits.maximum_vertex_displacement<=0.0||
    !finite(limits.quaternion_tolerance)||limits.quaternion_tolerance<0.0) {
  fail(DeformationDefect::InvalidInput,0U,"Mesh, pose or deformation limits are invalid or exceed configured caps.");
  return report;
 }
 for(std::size_t j=0;j<pose.size();++j) {
  const auto& t=pose[j];
  if(!finite_vec(t.bind_pivot)||!finite_vec(t.translation)||!finite_vec(t.scale)||
     t.scale.x<=0.0||t.scale.y<=0.0||t.scale.z<=0.0) {
   fail(DeformationDefect::InvalidInput,j,"Joint pose contains invalid pivot, translation or scale.");
   return report;
  }
  double qn=0.0;
  for(const auto q:t.rotation) { if(!finite(q)) { qn=-1.0; break; } qn+=q*q; }
  if(qn<=0.0||!finite(qn)||std::abs(qn-1.0)>limits.quaternion_tolerance) {
   fail(DeformationDefect::InvalidInput,j,"Joint rotation must be a finite unit quaternion.");
   return report;
  }
 }
 if(!validate_skin_weights(mesh)) {
  fail(DeformationDefect::InvalidInput,0U,"Mesh topology or skin influences failed validation.");
  return report;
 }
 report.positions.reserve(mesh.vertices.size());
 report.normals.reserve(mesh.vertices.size());
 for(std::size_t vi=0;vi<mesh.vertices.size();++vi) {
  const auto& vertex=mesh.vertices[vi];
  procgen::Vec3 p{},n{};
  for(std::size_t slot=0;slot<4U;++slot) {
   const double weight=vertex.skin.weights[slot];
   if(weight==0.0) continue;
   const auto& transform=pose[vertex.skin.joints[slot]];
   const auto local=subtract(vertex.position,transform.bind_pivot);
   const procgen::Vec3 scaled{local.x*transform.scale.x,local.y*transform.scale.y,local.z*transform.scale.z};
   const auto moved=add(add(transform.bind_pivot,rotate(transform.rotation,scaled)),transform.translation);
   p=add(p,multiply(moved,weight));
   const procgen::Vec3 normal_scaled{vertex.normal.x/transform.scale.x,
      vertex.normal.y/transform.scale.y,vertex.normal.z/transform.scale.z};
   n=add(n,multiply(rotate(transform.rotation,normal_scaled),weight));
  }
  if(!finite_vec(p)||!finite_vec(n)) {
   fail(DeformationDefect::NonFiniteOutput,vi,"Deformed vertex or normal is non-finite.");
   return report;
  }
  const double nl=std::hypot(n.x,n.y,n.z);
  if(!finite(nl)||nl<=1.0e-12) {
   fail(DeformationDefect::InvalidNormal,vi,"Deformed normal collapsed to zero.");
   return report;
  }
  n=multiply(n,1.0/nl);
  const auto displacement=subtract(p,vertex.position);
  const double distance=std::hypot(displacement.x,displacement.y,displacement.z);
  if(!finite(distance)) {
   fail(DeformationDefect::NonFiniteOutput,vi,"Vertex displacement is non-finite.");
   return report;
  }
  report.maximum_displacement=std::max(report.maximum_displacement,distance);
  if(distance>limits.maximum_vertex_displacement) {
   fail(DeformationDefect::ExcessiveDisplacement,vi,"Vertex displacement exceeds configured safety threshold.");
   return report;
  }
  report.positions.push_back(p);
  report.normals.push_back(n);
 }
 for(std::size_t ti=0;ti<mesh.indices.size();ti+=3U) {
  const auto ia=mesh.indices[ti],ib=mesh.indices[ti+1U],ic=mesh.indices[ti+2U];
  const auto rest_a=mesh.vertices[ia].position;
  const auto rest_b=mesh.vertices[ib].position;
  const auto rest_c=mesh.vertices[ic].position;
  const auto pose_a=report.positions[ia],pose_b=report.positions[ib],pose_c=report.positions[ic];
  const auto rest_n=cross(subtract(rest_b,rest_a),subtract(rest_c,rest_a));
  const auto pose_n=cross(subtract(pose_b,pose_a),subtract(pose_c,pose_a));
  const double rest_area=std::hypot(rest_n.x,rest_n.y,rest_n.z);
  const double pose_area=std::hypot(pose_n.x,pose_n.y,pose_n.z);
  if(!finite(pose_area)||pose_area<limits.minimum_triangle_area) {
   ++report.collapsed_triangles;
   fail(DeformationDefect::CollapsedTriangle,ti/3U,"Triangle collapsed below the configured area threshold.");
  } else if(dot(rest_n,pose_n)<0.0) {
   ++report.inverted_triangles;
   fail(DeformationDefect::InvertedTriangle,ti/3U,"Triangle orientation inverted during deformation.");
  }
  (void)rest_area;
 }
 report.valid=report.findings.empty();
 return report;
}
} // namespace mtbx::character
