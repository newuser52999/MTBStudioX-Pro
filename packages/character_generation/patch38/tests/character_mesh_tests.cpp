#include "mtbx/character/character_mesh.hpp"
#include <cmath>
#include <cstdint>
#include <iostream>
using namespace mtbx;
int main() {
 procgen::CharacterRecipe recipe{};
 const auto rig=procgen::generate_humanoid_rig(recipe);
 if(!rig.status||rig.rig.joints.size()!=16U) return 1;
 const auto mesh=character::generate_humanoid_mesh(recipe,rig.rig);
 if(!mesh.status) { std::cerr<<mesh.status.detail<<'\n'; return 2; }
 if(mesh.mesh.vertices.empty()||mesh.mesh.indices.empty()||mesh.mesh.joint_count!=16U) return 3;
 if(mesh.mesh.indices.size()%3U!=0U||!character::validate_skin_weights(mesh.mesh)) return 4;
 std::size_t oriented_triangles=0U;
 for(std::size_t i=0;i<mesh.mesh.indices.size();i+=3U) {
  const auto& p0=mesh.mesh.vertices[mesh.mesh.indices[i]].position;
  const auto& p1=mesh.mesh.vertices[mesh.mesh.indices[i+1U]].position;
  const auto& p2=mesh.mesh.vertices[mesh.mesh.indices[i+2U]].position;
  const double ax=p1.x-p0.x,ay=p1.y-p0.y,az=p1.z-p0.z;
  const double bx=p2.x-p0.x,by=p2.y-p0.y,bz=p2.z-p0.z;
  const double nx=ay*bz-az*by,ny=az*bx-ax*bz,nz=ax*by-ay*bx;
  const double area_squared=nx*nx+ny*ny+nz*nz;
  if(area_squared<=1.0e-20) continue;
  const auto& n0=mesh.mesh.vertices[mesh.mesh.indices[i]].normal;
  const auto& n1=mesh.mesh.vertices[mesh.mesh.indices[i+1U]].normal;
  const auto& n2=mesh.mesh.vertices[mesh.mesh.indices[i+2U]].normal;
  const double alignment=nx*(n0.x+n1.x+n2.x)+ny*(n0.y+n1.y+n2.y)+nz*(n0.z+n1.z+n2.z);
  if(!std::isfinite(alignment)||alignment<=0.0) return 11;
  ++oriented_triangles;
 }
 if(oriented_triangles==0U) return 12;
 std::size_t head_index=rig.rig.joints.size();
 for(std::size_t i=0;i<rig.rig.joints.size();++i)
  if(rig.rig.joints[i].name=="head") { head_index=i; break; }
 if(head_index==rig.rig.joints.size()) return 13;
 const std::size_t stride=static_cast<std::size_t>(12U)+1U;
 const std::size_t vertices_per_joint=(static_cast<std::size_t>(8U)+1U)*stride;
 const std::size_t sample=head_index*vertices_per_joint+2U*stride+2U;
 const auto& sampled_normal=mesh.mesh.vertices[sample].normal;
 constexpr double pi=3.1415926535897932384626433832795;
 const double phi=pi*2.0/8.0,theta=2.0*pi*2.0/12.0;
 const double sphere_x=std::sin(phi)*std::cos(theta);
 const double sphere_y=std::cos(phi);
 const double sphere_z=std::sin(phi)*std::sin(theta);
 const double head_radius=recipe.height*0.105;
 const double gx=sphere_x/head_radius,gy=sphere_y/(head_radius*1.25);
 const double gz=sphere_z/(head_radius*0.78);
 const double gl=std::sqrt(gx*gx+gy*gy+gz*gz);
 const double normal_alignment=(sampled_normal.x*gx+sampled_normal.y*gy+sampled_normal.z*gz)/gl;
 if(!std::isfinite(normal_alignment)||std::abs(normal_alignment-1.0)>1.0e-8) return 14;
 for(const auto& v:mesh.mesh.vertices) {
  const double n=std::sqrt(v.normal.x*v.normal.x+v.normal.y*v.normal.y+v.normal.z*v.normal.z);
  if(!std::isfinite(n)||std::abs(n-1.0)>1.0e-8) return 5;
  if(v.u<0.0||v.u>1.0||v.v<0.0||v.v>1.0) return 6;
 }
 auto low=character::MeshSettings{}; low.max_vertices=10U;
 if(character::generate_humanoid_mesh(recipe,rig.rig,low).status.error!=character::Error::ResourceLimit) return 7;
 auto invalid=recipe; invalid.height=0.0;
 if(character::generate_humanoid_mesh(invalid,rig.rig).status.error!=character::Error::InvalidRecipe) return 8;
 auto broken=rig.rig; broken.joints[2].parent=99;
 if(character::generate_humanoid_mesh(recipe,broken).status.error!=character::Error::InvalidSkeleton) return 9;
 auto resolution=character::MeshSettings{}; resolution.latitude_rings=1;
 if(character::generate_humanoid_mesh(recipe,rig.rig,resolution).status.error!=character::Error::InvalidResolution) return 10;
 std::cout<<"character_mesh_tests: 10 checks passed\n"; return 0;
}
