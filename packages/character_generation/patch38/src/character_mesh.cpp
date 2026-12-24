#include "mtbx/character/character_mesh.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
namespace mtbx::character {
namespace {
bool finite(double v) noexcept { return std::isfinite(v); }
double radius_for(const std::string& name,const procgen::CharacterRecipe& r) noexcept {
 if(name=="pelvis") return r.hip_width*0.52;
 if(name=="spine"||name=="chest") return r.shoulder_width*0.48;
 if(name=="head") return r.height*0.105;
 if(name.find("shoulder")!=std::string::npos) return r.shoulder_width*0.20;
 if(name.find("elbow")!=std::string::npos) return r.arm_length*0.105;
 if(name.find("wrist")!=std::string::npos) return r.arm_length*0.065;
 if(name.find("thumb")!=std::string::npos) return r.arm_length*0.03;
 if(name.find("index")!=std::string::npos||name.find("middle")!=std::string::npos||
    name.find("ring")!=std::string::npos||name.find("little")!=std::string::npos)
  return r.arm_length*0.025;
 if(name.find("hand")!=std::string::npos) return r.arm_length*0.095;
 if(name.find("hip")!=std::string::npos) return r.hip_width*0.23;
 if(name.find("knee")!=std::string::npos) return r.leg_length*0.095;
 if(name.find("ankle")!=std::string::npos) return r.leg_length*0.065;
 if(name.find("foot")!=std::string::npos) return r.leg_length*foot_radius_ratio;
 if(name=="neck") return r.height*0.045;
 return r.height*0.07;
}
bool valid_rig(const procgen::CharacterRig& rig) noexcept {
 if(rig.joints.size()<2U||rig.joints.size()>256U) return false;
 for(std::size_t i=0;i<rig.joints.size();++i) {
  const auto& j=rig.joints[i];
  if(j.name.empty()||!finite(j.bind_position.x)||!finite(j.bind_position.y)||
     !finite(j.bind_position.z)) return false;
  if(i==0U) { if(j.parent!=-1) return false; }
  else {
   if(j.parent<0||static_cast<std::size_t>(j.parent)>=i) return false;
   const auto& parent=rig.joints[static_cast<std::size_t>(j.parent)].bind_position;
   const double bone_length=std::hypot(j.bind_position.x-parent.x,
    j.bind_position.y-parent.y,j.bind_position.z-parent.z);
   if(!finite(bone_length)||bone_length<=1.0e-8) return false;
  }
  for(std::size_t k=0;k<i;++k) if(rig.joints[k].name==j.name) return false;
 }
 return true;
}
bool weights_for(const procgen::Vec3& p,const procgen::CharacterRig& rig,
 SkinInfluence& out) noexcept {
 std::array<std::pair<double,std::uint16_t>,4> nearest{{
  {std::numeric_limits<double>::max(),std::uint16_t{0}},
  {std::numeric_limits<double>::max(),std::uint16_t{0}},
  {std::numeric_limits<double>::max(),std::uint16_t{0}},
  {std::numeric_limits<double>::max(),std::uint16_t{0}}}};
 for(std::size_t i=0;i<rig.joints.size();++i) {
  const auto& q=rig.joints[i].bind_position;
  const double distance=std::hypot(p.x-q.x,p.y-q.y,p.z-q.z);
  if(!finite(distance)) return false;
  for(std::size_t slot=0;slot<nearest.size();++slot) {
   if(distance<nearest[slot].first) {
    for(std::size_t move=nearest.size()-1U;move>slot;--move) nearest[move]=nearest[move-1U];
    nearest[slot]={distance,static_cast<std::uint16_t>(i)}; break;
   }
  }
 }
 const std::size_t influence_count=std::min(nearest.size(),rig.joints.size());
 if(influence_count==0U||!finite(nearest[0].first)) return false;
 if(nearest[0].first==0.0) {
  out={};
  out.joints[0]=nearest[0].second;
  out.weights[0]=1.0;
  return true;
 }
 double total=0.0;
 std::size_t active_count=0U;
 for(std::size_t i=0;i<influence_count;++i) {
  const double ratio=nearest[0].first/nearest[i].first;
  const double weight=ratio*ratio;
  if(!finite(weight)||weight<0.0) return false;
  // Extremely distant joints can underflow to zero; omit them rather than
  // leaving a non-canonical zero-weight slot with a nonzero joint index.
  if(weight==0.0) continue;
  out.joints[active_count]=nearest[i].second;
  out.weights[active_count]=weight;
  total+=weight;
  ++active_count;
 }
 if(active_count==0U||!finite(total)||total<=0.0) return false;
 for(std::size_t i=0;i<active_count;++i) out.weights[i]/=total;
 return true;
}
}
Result generate_humanoid_mesh(const procgen::CharacterRecipe& recipe,
 const procgen::CharacterRig& rig,const MeshSettings& settings) {
 Result out{};
 if(!finite(recipe.height)||!finite(recipe.shoulder_width)||!finite(recipe.hip_width)||
    !finite(recipe.arm_length)||!finite(recipe.leg_length)||recipe.height<0.5||
    recipe.height>4.0||recipe.shoulder_width<=0.0||recipe.hip_width<=0.0||
    recipe.arm_length<=0.0||recipe.leg_length<=0.0) {
  out.status={Error::InvalidRecipe,"character recipe contains invalid dimensions"}; return out;
 }
 if(!valid_rig(rig)) {
  out.status={Error::InvalidSkeleton,"skeleton must have unique names and parent-before-child joints"}; return out;
 }
 if(settings.latitude_rings<3U||settings.longitude_segments<6U||
    settings.latitude_rings>64U||settings.longitude_segments>128U||settings.max_vertices==0U) {
  out.status={Error::InvalidResolution,"mesh resolution or vertex cap is outside supported bounds"}; return out;
 }
 const std::uint64_t per_joint=(static_cast<std::uint64_t>(settings.latitude_rings)+1ULL)*
  (static_cast<std::uint64_t>(settings.longitude_segments)+1ULL);
 const std::uint64_t vertices=per_joint*static_cast<std::uint64_t>(rig.joints.size());
 const std::uint64_t triangles=static_cast<std::uint64_t>(settings.latitude_rings)*
  settings.longitude_segments*2ULL*static_cast<std::uint64_t>(rig.joints.size());
 if(vertices>settings.max_vertices||vertices>UINT32_MAX||triangles>UINT32_MAX/3ULL) {
  out.status={Error::ResourceLimit,"character mesh exceeds configured vertex or index limits"}; return out;
 }
 out.mesh.vertices.reserve(static_cast<std::size_t>(vertices));
 out.mesh.indices.reserve(static_cast<std::size_t>(triangles*3ULL));
 out.mesh.joint_count=static_cast<std::uint32_t>(rig.joints.size());
 out.mesh.bounds.minimum={std::numeric_limits<double>::max(),std::numeric_limits<double>::max(),std::numeric_limits<double>::max()};
 out.mesh.bounds.maximum={std::numeric_limits<double>::lowest(),std::numeric_limits<double>::lowest(),std::numeric_limits<double>::lowest()};
 constexpr double pi=3.1415926535897932384626433832795;
 for(std::size_t joint_index=0;joint_index<rig.joints.size();++joint_index) {
  const auto& joint=rig.joints[joint_index];
  // Root is a motion control at ground level. Keep the stable vertex block
  // layout, but use its surface for the waist between pelvis and spine.
  const bool waist=joint_index==0U&&joint.name=="root"&&rig.joints.size()>2U&&
                   rig.joints[1].name=="pelvis"&&rig.joints[2].name=="spine";
  auto center=joint.bind_position;
  if(waist) {
   const auto& a=rig.joints[1].bind_position;
   const auto& b=rig.joints[2].bind_position;
   center={std::lerp(a.x,b.x,0.5),std::lerp(a.y,b.y,0.5),std::lerp(a.z,b.z,0.5)};
  }
  const double radius=radius_for(joint.name,recipe);
  const double rx=radius;
  const double ry=(joint.name=="head"||joint.name=="chest"||joint.name=="pelvis")?radius*1.25:radius;
  const double rz=radius*0.78;
  const auto base=static_cast<std::uint32_t>(out.mesh.vertices.size());
  for(std::uint32_t lat=0;lat<=settings.latitude_rings;++lat) {
   const double v=static_cast<double>(lat)/static_cast<double>(settings.latitude_rings);
   const double phi=pi*v;
   const double sy=std::cos(phi), ring=(lat==settings.latitude_rings?0.0:std::sin(phi));
   for(std::uint32_t lon=0;lon<=settings.longitude_segments;++lon) {
    const double u=static_cast<double>(lon)/static_cast<double>(settings.longitude_segments);
    const double theta=2.0*pi*u;
    const procgen::Vec3 unit_sphere_normal{ring*std::cos(theta),sy,ring*std::sin(theta)};
    const procgen::Vec3 position{center.x+rx*unit_sphere_normal.x,
     center.y+ry*unit_sphere_normal.y,center.z+rz*unit_sphere_normal.z};
    // Transform the sphere normal by the inverse transpose of the ellipsoid scale.
    const double gx=unit_sphere_normal.x/rx;
    const double gy=unit_sphere_normal.y/ry;
    const double gz=unit_sphere_normal.z/rz;
    const double gradient_length=std::sqrt(gx*gx+gy*gy+gz*gz);
    if(!finite(gradient_length)||gradient_length<=0.0) {
     out.status={Error::NonFiniteGeometry,"generated character contains an invalid surface normal"}; return out;
    }
    const procgen::Vec3 normal{gx/gradient_length,gy/gradient_length,gz/gradient_length};
    if(!finite(position.x)||!finite(position.y)||!finite(position.z)) {
     out.status={Error::NonFiniteGeometry,"generated character contains non-finite vertices"}; return out;
    }
    SkinInfluence skin{};
    // Keep shells at high-flexion joints attached to their
    // joints. Nearest-bone weights cross limbs and fold the torso
    // during a deep mantle or full stride.
    if(waist) {
     skin.joints={1,2,0,0};
     skin.weights={0.5,0.5,0,0};
    } else if(joint.name=="pelvis"||joint.name=="spine"||joint.name=="chest"||
              joint.name=="left_shoulder"||joint.name=="right_shoulder"||
              joint.name=="left_elbow"||joint.name=="right_elbow"||
              joint.name=="left_wrist"||joint.name=="right_wrist"||
              joint.name=="neck"||joint.name=="left_hip"||joint.name=="right_hip"||
              joint.name=="head"||joint.name=="left_knee"||joint.name=="right_knee"||
              joint.name=="left_ankle"||joint.name=="right_ankle"||
              joint.name=="left_foot"||joint.name=="right_foot") {
     skin.joints[0]=static_cast<std::uint16_t>(joint_index);
     skin.weights[0]=1.0;
    } else if(!weights_for(position,rig,skin)) {
     out.status={Error::NonFiniteGeometry,"generated character contains invalid skinning distances"}; return out;
    }
    out.mesh.vertices.push_back({position,normal,u,v,skin});
    out.mesh.bounds.minimum.x=std::min(out.mesh.bounds.minimum.x,position.x);
    out.mesh.bounds.minimum.y=std::min(out.mesh.bounds.minimum.y,position.y);
    out.mesh.bounds.minimum.z=std::min(out.mesh.bounds.minimum.z,position.z);
    out.mesh.bounds.maximum.x=std::max(out.mesh.bounds.maximum.x,position.x);
    out.mesh.bounds.maximum.y=std::max(out.mesh.bounds.maximum.y,position.y);
    out.mesh.bounds.maximum.z=std::max(out.mesh.bounds.maximum.z,position.z);
   }
  }
  const std::uint32_t stride=settings.longitude_segments+1U;
  for(std::uint32_t lat=0;lat<settings.latitude_rings;++lat) {
   for(std::uint32_t lon=0;lon<settings.longitude_segments;++lon) {
    const std::uint32_t a=base+lat*stride+lon,b=a+stride,c=a+1U,d=b+1U;
    // The first triangle collapses at the north pole (a == c in position),
    // and the second collapses at the south pole (b == d in position).
    if(lat>0U) out.mesh.indices.insert(out.mesh.indices.end(),{a,c,b});
    if(lat+1U<settings.latitude_rings)
     out.mesh.indices.insert(out.mesh.indices.end(),{b,c,d});
   }
  }
 }
 if(!validate_character_mesh(out.mesh)) {
  out.status={Error::NonFiniteGeometry,"generated character mesh failed geometry, bounds, normal, UV or skin validation"};
  out.mesh={}; return out;
 }
 return out;
}
bool validate_skin_weights(const CharacterMesh& mesh) noexcept {
 if(mesh.joint_count==0U||mesh.vertices.empty()||mesh.indices.empty()||mesh.indices.size()%3U!=0U) return false;
 for(const auto& v:mesh.vertices) {
  double total=0.0;
  bool padding=false;
  for(std::size_t i=0;i<4U;++i) {
   const double weight=v.skin.weights[i];
   if(!finite(weight)||weight<0.0) return false;
   if(weight==0.0) {
    padding=true;
    if(v.skin.joints[i]!=0U) return false;
    continue;
   }
   if(padding||v.skin.joints[i]>=mesh.joint_count) return false;
   for(std::size_t previous=0;previous<i;++previous)
    if(v.skin.weights[previous]>0.0&&v.skin.joints[previous]==v.skin.joints[i]) return false;
   total+=weight;
  }
  if(!finite(total)||std::abs(total-1.0)>1.0e-8) return false;
 }
 for(const auto index:mesh.indices) if(index>=mesh.vertices.size()) return false;
 return true;
}
bool validate_character_mesh(const CharacterMesh& mesh) noexcept {
 if(!validate_skin_weights(mesh)) return false;
 for(std::size_t tri=0;tri<mesh.indices.size();tri+=3U) {
  const auto& va=mesh.vertices[mesh.indices[tri]];
  const auto& vb=mesh.vertices[mesh.indices[tri+1U]];
  const auto& vc=mesh.vertices[mesh.indices[tri+2U]];
  const auto& a=va.position;
  const auto& b=vb.position;
  const auto& c=vc.position;
  const double abx=b.x-a.x,aby=b.y-a.y,abz=b.z-a.z;
  const double acx=c.x-a.x,acy=c.y-a.y,acz=c.z-a.z;
  const double nx=aby*acz-abz*acy;
  const double ny=abz*acx-abx*acz;
  const double nz=abx*acy-aby*acx;
  const double area=std::hypot(nx,ny,nz);
  if(!finite(area)||area<=1.0e-12) return false;
  const double normal_x=va.normal.x+vb.normal.x+vc.normal.x;
  const double normal_y=va.normal.y+vb.normal.y+vc.normal.y;
  const double normal_z=va.normal.z+vb.normal.z+vc.normal.z;
  const double alignment=nx*normal_x+ny*normal_y+nz*normal_z;
  if(!finite(alignment)||alignment<=0.0) return false;
 }
 const auto finite_vec=[](const procgen::Vec3& v) noexcept {
  return finite(v.x)&&finite(v.y)&&finite(v.z);
 };
 if(!finite_vec(mesh.bounds.minimum)||!finite_vec(mesh.bounds.maximum)||
    mesh.bounds.minimum.x>mesh.bounds.maximum.x||
    mesh.bounds.minimum.y>mesh.bounds.maximum.y||
    mesh.bounds.minimum.z>mesh.bounds.maximum.z) return false;
 constexpr double normal_tolerance=1.0e-6;
 constexpr double bounds_tolerance=1.0e-9;
 for(const auto& vertex:mesh.vertices) {
  if(!finite_vec(vertex.position)||!finite_vec(vertex.normal)||
     !finite(vertex.u)||!finite(vertex.v)||vertex.u<0.0||vertex.u>1.0||
     vertex.v<0.0||vertex.v>1.0) return false;
  const double normal_length=std::hypot(vertex.normal.x,vertex.normal.y,vertex.normal.z);
  if(!finite(normal_length)||std::abs(normal_length-1.0)>normal_tolerance) return false;
  if(vertex.position.x<mesh.bounds.minimum.x-bounds_tolerance||
     vertex.position.y<mesh.bounds.minimum.y-bounds_tolerance||
     vertex.position.z<mesh.bounds.minimum.z-bounds_tolerance||
     vertex.position.x>mesh.bounds.maximum.x+bounds_tolerance||
     vertex.position.y>mesh.bounds.maximum.y+bounds_tolerance||
     vertex.position.z>mesh.bounds.maximum.z+bounds_tolerance) return false;
 }
 return true;
}
std::vector<MeshDiagnostic> inspect_character_mesh(const CharacterMesh& mesh) {
 std::vector<MeshDiagnostic> findings;
 const auto add=[&](MeshDefect defect,const char* detail) {
  for(const auto& existing:findings) if(existing.defect==defect) return;
  findings.push_back({defect,detail});
 };
 if(mesh.vertices.empty()||mesh.indices.empty()||mesh.joint_count==0U) {
  add(MeshDefect::EmptyMesh,"mesh has no vertices, indices or joints");
  return findings;
 }
 if(mesh.indices.size()%3U!=0U)
  add(MeshDefect::InvalidIndexCount,"index count is not divisible by three");
 const auto finite_vec=[](const procgen::Vec3& v) noexcept {
  return finite(v.x)&&finite(v.y)&&finite(v.z);
 };
 if(!finite_vec(mesh.bounds.minimum)||!finite_vec(mesh.bounds.maximum)||
    mesh.bounds.minimum.x>mesh.bounds.maximum.x||
    mesh.bounds.minimum.y>mesh.bounds.maximum.y||
    mesh.bounds.minimum.z>mesh.bounds.maximum.z)
  add(MeshDefect::InvalidBounds,"mesh bounds are non-finite or inverted");

 constexpr double normal_tolerance=1.0e-6;
 constexpr double bounds_tolerance=1.0e-9;
 for(const auto& vertex:mesh.vertices) {
  if(!finite_vec(vertex.position)) add(MeshDefect::NonFinitePosition,"vertex position is non-finite");
  if(!finite_vec(vertex.normal)) add(MeshDefect::NonFiniteNormal,"vertex normal is non-finite");
  else {
   const double length=std::hypot(vertex.normal.x,vertex.normal.y,vertex.normal.z);
   if(!finite(length)||std::abs(length-1.0)>normal_tolerance)
    add(MeshDefect::InvalidNormalLength,"vertex normal is not unit length");
  }
  if(!finite(vertex.u)||!finite(vertex.v)||vertex.u<0.0||vertex.u>1.0||vertex.v<0.0||vertex.v>1.0)
   add(MeshDefect::InvalidUv,"vertex UV coordinates are non-finite or outside [0,1]");
  if(finite_vec(vertex.position)&&finite_vec(mesh.bounds.minimum)&&finite_vec(mesh.bounds.maximum)&&
     (vertex.position.x<mesh.bounds.minimum.x-bounds_tolerance||
      vertex.position.y<mesh.bounds.minimum.y-bounds_tolerance||
      vertex.position.z<mesh.bounds.minimum.z-bounds_tolerance||
      vertex.position.x>mesh.bounds.maximum.x+bounds_tolerance||
      vertex.position.y>mesh.bounds.maximum.y+bounds_tolerance||
      vertex.position.z>mesh.bounds.maximum.z+bounds_tolerance))
   add(MeshDefect::InvalidBounds,"vertex lies outside declared mesh bounds");

  double total=0.0;
  bool padding=false;
  for(std::size_t i=0;i<4U;++i) {
   const double weight=vertex.skin.weights[i];
   if(!finite(weight)||weight<0.0) {
    add(MeshDefect::InvalidSkinWeights,"skin weight is non-finite or negative");
    continue;
   }
   if(weight==0.0) {
    padding=true;
    if(vertex.skin.joints[i]!=0U)
     add(MeshDefect::InvalidSkinWeights,"zero-weight skin padding must use joint index zero");
    continue;
   }
   if(padding||vertex.skin.joints[i]>=mesh.joint_count) {
    add(MeshDefect::InvalidSkinWeights,"skin influences are not compact or joint index is out of range");
    continue;
   }
   for(std::size_t previous=0;previous<i;++previous)
    if(vertex.skin.weights[previous]>0.0&&vertex.skin.joints[previous]==vertex.skin.joints[i])
     add(MeshDefect::InvalidSkinWeights,"duplicate active skin joint influence");
   total+=weight;
  }
  if(!finite(total)||std::abs(total-1.0)>1.0e-8)
   add(MeshDefect::InvalidSkinWeights,"active skin weights do not sum to one");
 }
 for(const auto index:mesh.indices)
  if(index>=mesh.vertices.size()) add(MeshDefect::IndexOutOfRange,"triangle index exceeds vertex array");

 if(mesh.indices.size()%3U==0U) {
  for(std::size_t tri=0;tri<mesh.indices.size();tri+=3U) {
   const auto ia=mesh.indices[tri],ib=mesh.indices[tri+1U],ic=mesh.indices[tri+2U];
   if(ia>=mesh.vertices.size()||ib>=mesh.vertices.size()||ic>=mesh.vertices.size()) continue;
   const auto& a=mesh.vertices[ia];
   const auto& b=mesh.vertices[ib];
   const auto& c=mesh.vertices[ic];
   if(!finite_vec(a.position)||!finite_vec(b.position)||!finite_vec(c.position)) continue;
   const double abx=b.position.x-a.position.x,aby=b.position.y-a.position.y,abz=b.position.z-a.position.z;
   const double acx=c.position.x-a.position.x,acy=c.position.y-a.position.y,acz=c.position.z-a.position.z;
   const double nx=aby*acz-abz*acy,ny=abz*acx-abx*acz,nz=abx*acy-aby*acx;
   const double area=std::hypot(nx,ny,nz);
   if(!finite(area)||area<=1.0e-12) {
    add(MeshDefect::DegenerateTriangle,"triangle has zero or non-finite geometric area");
    continue;
   }
   if(finite_vec(a.normal)&&finite_vec(b.normal)&&finite_vec(c.normal)) {
    const double facing=nx*(a.normal.x+b.normal.x+c.normal.x)+
                        ny*(a.normal.y+b.normal.y+c.normal.y)+
                        nz*(a.normal.z+b.normal.z+c.normal.z);
    if(!finite(facing)||facing<=0.0)
     add(MeshDefect::InwardFacingTriangle,"triangle winding opposes its vertex normals");
   }
  }
 }
 return findings;
}


MeshRepairResult rebuild_skin_weights(const CharacterMesh& input,
                                      const procgen::CharacterRig& rig) {
 MeshRepairResult result;
 if(!valid_rig(rig)||rig.joints.size()!=input.joint_count) {
  result.detail="Cannot rebuild skin weights: bind-pose rig is invalid or joint count does not match the mesh.";
  return result;
 }
 if(input.vertices.empty()||input.indices.empty()||input.indices.size()%3U!=0U) {
  result.detail="Cannot rebuild skin weights: mesh topology is empty or malformed.";
  return result;
 }
 // Validate all geometry and metadata independently of the damaged skin data.
 CharacterMesh geometry_check=input;
 for(auto& vertex:geometry_check.vertices) {
  vertex.skin={};
  vertex.skin.joints[0]=0U;
  vertex.skin.weights[0]=1.0;
 }
 if(!validate_character_mesh(geometry_check)) {
  result.detail="Cannot rebuild skin weights: geometry, normals, UVs, bounds or topology is invalid.";
  return result;
 }
 CharacterMesh candidate=input;
 for(auto& vertex:candidate.vertices) {
  SkinInfluence repaired{};
  if(!weights_for(vertex.position,rig,repaired)) {
   result.detail="Cannot rebuild skin weights: bind-pose distance calculation failed.";
   return result;
  }
  vertex.skin=repaired;
 }
 if(!validate_character_mesh(candidate)) {
  result.detail="Rebuilt skin weights failed full mesh validation; original mesh was not changed.";
  return result;
 }
 result.success=true;
 result.repaired_mesh=std::move(candidate);
 result.detail="Four-influence skin weights rebuilt from nearest bind-pose joints; geometry, topology, normals, UVs and bounds preserved.";
 return result;
}
MeshRepairResult rebuild_vertex_normals(const CharacterMesh& input) {
 MeshRepairResult result;
 if(!validate_skin_weights(input)) {
  result.detail="Cannot rebuild normals: topology, triangle area or skin weights are invalid.";
  return result;
 }
 const auto finite_vec=[](const procgen::Vec3& v) noexcept {
  return finite(v.x)&&finite(v.y)&&finite(v.z);
 };
 if(!finite_vec(input.bounds.minimum)||!finite_vec(input.bounds.maximum)||
    input.bounds.minimum.x>input.bounds.maximum.x||
    input.bounds.minimum.y>input.bounds.maximum.y||
    input.bounds.minimum.z>input.bounds.maximum.z) {
  result.detail="Cannot rebuild normals: mesh bounds are invalid.";
  return result;
 }
 for(const auto& vertex:input.vertices) {
  if(!finite_vec(vertex.position)||!finite(vertex.u)||!finite(vertex.v)||
     vertex.u<0.0||vertex.u>1.0||vertex.v<0.0||vertex.v>1.0||
     vertex.position.x<input.bounds.minimum.x-1.0e-9||
     vertex.position.y<input.bounds.minimum.y-1.0e-9||
     vertex.position.z<input.bounds.minimum.z-1.0e-9||
     vertex.position.x>input.bounds.maximum.x+1.0e-9||
     vertex.position.y>input.bounds.maximum.y+1.0e-9||
     vertex.position.z>input.bounds.maximum.z+1.0e-9) {
   result.detail="Cannot rebuild normals: positions, UVs or bounds are invalid.";
   return result;
  }
 }
 std::vector<procgen::Vec3> accumulated(input.vertices.size());
 for(std::size_t tri=0;tri<input.indices.size();tri+=3U) {
  const auto& a=input.vertices[input.indices[tri]].position;
  const auto& b=input.vertices[input.indices[tri+1U]].position;
  const auto& c=input.vertices[input.indices[tri+2U]].position;
  const double abx=b.x-a.x,aby=b.y-a.y,abz=b.z-a.z;
  const double acx=c.x-a.x,acy=c.y-a.y,acz=c.z-a.z;
  const procgen::Vec3 face{aby*acz-abz*acy,abz*acx-abx*acz,abx*acy-aby*acx};
  if(!finite_vec(face)||std::hypot(face.x,face.y,face.z)<=1.0e-12) {
   result.detail="Cannot rebuild normals: degenerate or non-finite face.";
   return result;
  }
  for(const auto index:{input.indices[tri],input.indices[tri+1U],input.indices[tri+2U]}) {
   auto& sum=accumulated[index];
   sum.x+=face.x; sum.y+=face.y; sum.z+=face.z;
   if(!finite_vec(sum)) {
    result.detail="Cannot rebuild normals: accumulated vertex normal overflowed.";
    return result;
   }
  }
 }
 // One duplicate at each UV pole has no incident triangle. Use its
 // coincident neighbour without welding vertices across mesh parts.
 CharacterMesh candidate=input;
 for(std::size_t i=0;i<candidate.vertices.size();++i) {
  const auto& v=input.vertices[i];
  if((v.v==0.0||v.v==1.0)&&((v.u==0.0&&i+1U<input.vertices.size())||(v.u==1.0&&i>0U))) {
   const auto adjacent=v.u==0.0?i+1U:i-1U;
   const auto& other=input.vertices[adjacent];
   const auto& sum=accumulated[i];
   if(sum.x==0.0&&sum.y==0.0&&sum.z==0.0&&other.v==v.v&&
      other.position.x==v.position.x&&other.position.y==v.position.y&&other.position.z==v.position.z)
    accumulated[i]=accumulated[adjacent];
  }
  const double length=std::hypot(accumulated[i].x,accumulated[i].y,accumulated[i].z);
  if(!finite(length)||length<=1.0e-12) {
   result.detail="Cannot rebuild normals: a vertex is isolated or its adjacent faces cancel.";
   return result;
  }
  candidate.vertices[i].normal={accumulated[i].x/length,
                                accumulated[i].y/length,
                                accumulated[i].z/length};
 }
 if(!validate_character_mesh(candidate)) {
  result.detail="Rebuilt mesh failed full validation; original mesh was not changed.";
  return result;
 }
 result.success=true;
 result.repaired_mesh=std::move(candidate);
 result.detail="Vertex normals rebuilt from area-weighted triangle faces; topology, positions, UVs, skin weights and bounds preserved.";
 return result;
}
} // namespace mtbx::character
