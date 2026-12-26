#include "mtbx/production/stage_builder.hpp"
#include "stage_surface.hpp"
#include "stage_arithmetic.hpp"
#include "stage_fields.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <limits>
#include <utility>
namespace mtbx::production {
namespace {
bool add_bytes(std::uint64_t& total,std::uint64_t count,std::uint64_t element) noexcept {
 if(element!=0U&&count>std::numeric_limits<std::uint64_t>::max()/element) return false;
 const auto bytes=count*element;
 if(total>std::numeric_limits<std::uint64_t>::max()-bytes) return false;
 total+=bytes; return true;
}
bool finite_vec(const procgen::Vec3& v) noexcept {
 return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
bool unit_upward(const procgen::Vec3& n) noexcept {
 // Reject overlarge components before squaring. The terrain generator
 // normalizes in double and always emits the upward-facing hemisphere.
 if(!finite_vec(n)||n.y<=0.0||std::max({std::abs(n.x),n.y,std::abs(n.z)})>2.0) return false;
 return std::abs(n.x*n.x+n.y*n.y+n.z*n.z-1.0)<=32.0*std::numeric_limits<double>::epsilon();
}
bool same_vec(const procgen::Vec3& a,const procgen::Vec3& b) noexcept {
 return a.x==b.x&&a.y==b.y&&a.z==b.z;
}
// Public StageBundle is mutable: validate its structure before trusting it.
bool valid_bundle(const StageBundle& b) noexcept {
 const auto& t=b.terrain; const auto& m=b.terrain_mesh;
 const auto sx=t.samples_x,sz=t.samples_z;
 const auto n=static_cast<std::uint64_t>(sx)*sz;
 if(!detail::stage_reference(b.stage_id)||sx<2U||sz<2U||n>1'048'576ULL||
    !std::isfinite(t.size_x)||!std::isfinite(t.size_z)||t.size_x<=0.0||t.size_z<=0.0||
    t.heights.size()!=n||t.normals.size()!=n||m.vertices.size()!=n||b.placements.size()>4096U||
    m.indices.size()!=static_cast<std::uint64_t>(sx-1U)*(sz-1U)*6U) return false;
 double low=t.heights[0],high=low;
 for(std::uint32_t z=0;z<sz;++z) {
  for(std::uint32_t x=0;x<sx;++x) {
   const auto i=static_cast<std::size_t>(z)*sx+x;
   const auto& v=m.vertices[i];
   const double px=m.vertices[x].position.x;
   const double pz=m.vertices[static_cast<std::size_t>(z)*sx].position.z;
   if(!finite_vec(v.position)||!unit_upward(v.normal)||
      !std::isfinite(t.heights[i])||v.position.y!=t.heights[i]||!same_vec(v.normal,t.normals[i])||
      v.position.x!=px||v.position.z!=pz||
      v.u!=static_cast<double>(x)/static_cast<double>(sx-1U)||
      v.v!=static_cast<double>(z)/static_cast<double>(sz-1U)||
      px!=t.size_x*v.u||pz!=t.size_z*v.v) return false;
   if((x==0U&&px!=0.0)||(x==sx-1U&&px!=t.size_x)||
      (x>0U&&px<=m.vertices[x-1U].position.x)||
      (z==0U&&pz!=0.0)||(z==sz-1U&&pz!=t.size_z)||
      (z>0U&&pz<=m.vertices[static_cast<std::size_t>(z-1U)*sx].position.z)) return false;
   low=std::min(low,v.position.y); high=std::max(high,v.position.y);
  }
 }
 if(!same_vec(m.bounds.minimum,{0.0,low,0.0})||!same_vec(m.bounds.maximum,{t.size_x,high,t.size_z})) return false;
 std::size_t k=0U;
 for(std::uint32_t z=0;z+1U<sz;++z) {
  for(std::uint32_t x=0;x+1U<sx;++x) {
   const auto a=z*sx+x, b0=a+sx, c=a+1U, d=b0+1U;
   if(m.indices[k++]!=a||m.indices[k++]!=b0||m.indices[k++]!=c||
      m.indices[k++]!=c||m.indices[k++]!=b0||m.indices[k++]!=d) return false;
  }
 }
 // The generator assigns a distinct ID to every accepted attempt.
 std::array<std::uint64_t,4096> ids;
 auto end=ids.begin();
 for(const auto& placement:b.placements) *end++=placement.stable_id;
 std::sort(ids.begin(),end);
 if(std::adjacent_find(ids.begin(),end)!=end) return false;
 for(const auto& placement:b.placements) {
  const auto& p=placement.position;
  if(!finite_vec(p)||p.x<0.0||p.x>t.size_x||p.z<0.0||p.z>t.size_z) return false;
  const double expected=detail::sample_height(t,m,p.x,p.z);
  if(!std::isfinite(expected)) return false;
  const double scale=std::max({1.0,std::abs(expected),std::abs(p.y)});
  if(std::abs(p.y/scale-expected/scale)>16.0*std::numeric_limits<double>::epsilon()) return false;
 }
 return true;
}
}
StagePlan plan_stage(const StageBuildSettings& settings) {
 const detail::StageArithmetic arithmetic;
 if(!arithmetic) return {{Error::TerrainGenerationFailed,"stage arithmetic unavailable"},0U};
 StagePlan out{};
 if(!detail::stage_reference(settings.stage_id)) {
  out.status={Error::MissingStageId,"stage ID is required"}; return out;
 }
 if(settings.budget.max_vertices==0U||settings.budget.max_triangles==0U||
    settings.budget.max_memory_bytes==0U) {
  out.status={Error::MemoryBudgetExceeded,"stage budgets must be non-zero"}; return out;
 }
 if(settings.scatter.min_x<0.0||settings.scatter.min_z<0.0||
    settings.scatter.max_x>settings.terrain.size_x||
    settings.scatter.max_z>settings.terrain.size_z) {
  out.status={Error::InvalidScatterBounds,"scatter bounds must remain inside terrain extents"}; return out;
 }
 // Match the generator's hard limits before computing mesh counts.
 const auto sx=settings.terrain.samples_x, sz=settings.terrain.samples_z;
 const auto planned_vertices=static_cast<std::uint64_t>(sx)*sz;
 if(sx<2U||sz<2U||planned_vertices>1'048'576ULL) {
  out.status={Error::TerrainGenerationFailed,"terrain dimensions exceed generator limits"}; return out;
 }
 if(settings.scatter.requested_count>4096U) {
  out.status={Error::ScatterGenerationFailed,"scatter count exceeds generator limit"}; return out;
 }
 const auto planned_indices=static_cast<std::uint64_t>(sx-1U)*(sz-1U)*6U;
 if(planned_vertices>settings.budget.max_vertices) {
  out.status={Error::VertexBudgetExceeded,"planned terrain exceeds vertex budget"}; return out;
 }
 if(planned_indices/3U>settings.budget.max_triangles) {
  out.status={Error::TriangleBudgetExceeded,"planned terrain exceeds triangle budget"}; return out;
 }
 // Include the scatter reservation even if spacing prevents filling it.
 std::uint64_t planned_bytes=0U;
 if(!add_bytes(planned_bytes,planned_vertices,sizeof(procgen::MeshVertex))||
    !add_bytes(planned_bytes,planned_indices,sizeof(std::uint32_t))||
    !add_bytes(planned_bytes,planned_vertices,sizeof(double))||
    !add_bytes(planned_bytes,planned_vertices,sizeof(procgen::Vec3))||
    !add_bytes(planned_bytes,settings.scatter.requested_count,sizeof(procgen::Placement))) {
  out.status={Error::SizeOverflow,"planned stage memory estimate overflowed"}; return out;
 }
 if(planned_bytes>settings.budget.max_memory_bytes) {
  out.status={Error::MemoryBudgetExceeded,"planned stage exceeds configured memory budget"}; return out;
 }
 // Retain the existing budget error priority. Reject invalid settings
 // before admitting the whole terrain or generating its vertex arrays.
 const auto& t=settings.terrain;
 if(!std::isfinite(t.size_x)||!std::isfinite(t.size_z)||!std::isfinite(t.base_height)||
    !std::isfinite(t.amplitude)||!std::isfinite(t.frequency)||!std::isfinite(t.persistence)||
    t.size_x<=0.0||t.size_z<=0.0||t.amplitude<0.0||t.frequency<=0.0||
    t.persistence<=0.0||t.persistence>1.0||t.octaves==0U||t.octaves>12U) {
  out.status={Error::TerrainGenerationFailed,"invalid terrain parameters"}; return out;
 }
 // Match Patch 35's exact lattice and spacing constraints. The generator
 // still checks values that depend on the sampled heights and normals.
 const double last=static_cast<double>(std::max(sx,sz)-1U);
 if(t.frequency>std::ldexp(0x1p52/last,-static_cast<int>(t.octaves-1U))||
    t.size_x/static_cast<double>(sx-1U)<=0.0||t.size_z/static_cast<double>(sz-1U)<=0.0) {
  out.status={Error::TerrainGenerationFailed,"unrepresentable terrain lattice or spacing"}; return out;
 }
 // Reuse the generator's bounds and spacing checks without sampling.
 auto probe=settings.scatter;
 probe.requested_count=0U;
 const auto check=procgen::generate_scatter(probe);
 if(!check.status) {
  out.status={Error::ScatterGenerationFailed,check.status.detail}; return out;
 }
 out.payload_bytes=planned_bytes;
 return out;
}
StageResult prepare_stage(const StageBuildSettings& settings) {
 const auto plan=plan_stage(settings);
 if(!plan.status) return {plan.status,{}};
 StageResult out{};
 const detail::StageArithmetic arithmetic;
 if(!arithmetic) return {{Error::TerrainGenerationFailed,"stage arithmetic unavailable"},{}};
 auto terrain=procgen::generate_terrain(settings.terrain);
 if(!terrain.status) {
  out.status={Error::TerrainGenerationFailed,terrain.status.detail}; return out;
 }
 auto mesh=procgen::build_terrain_mesh(terrain.terrain);
 if(!mesh.status) {
  out.status={Error::TerrainMeshFailed,mesh.status.detail}; return out;
 }
 auto scatter=procgen::generate_scatter(settings.scatter);
 if(!scatter.status) {
  out.status={Error::ScatterGenerationFailed,scatter.status.detail}; return out;
 }
 const auto vertices=static_cast<std::uint64_t>(mesh.mesh.vertices.size());
 const auto triangles=static_cast<std::uint64_t>(mesh.mesh.indices.size()/3U);
 if(vertices>settings.budget.max_vertices) {
  out.status={Error::VertexBudgetExceeded,"generated terrain exceeds vertex budget"}; return out;
 }
 if(triangles>settings.budget.max_triangles) {
  out.status={Error::TriangleBudgetExceeded,"generated terrain exceeds triangle budget"}; return out;
 }
 std::uint64_t bytes=0U;
 if(!add_bytes(bytes,static_cast<std::uint64_t>(mesh.mesh.vertices.capacity()),static_cast<std::uint64_t>(sizeof(procgen::MeshVertex)))||
    !add_bytes(bytes,static_cast<std::uint64_t>(mesh.mesh.indices.capacity()),
               static_cast<std::uint64_t>(sizeof(std::uint32_t)))||
    !add_bytes(bytes,static_cast<std::uint64_t>(terrain.terrain.heights.capacity()),
               static_cast<std::uint64_t>(sizeof(double)))||
    !add_bytes(bytes,static_cast<std::uint64_t>(terrain.terrain.normals.capacity()),
               static_cast<std::uint64_t>(sizeof(procgen::Vec3)))||
    !add_bytes(bytes,static_cast<std::uint64_t>(scatter.placements.capacity()),
               static_cast<std::uint64_t>(sizeof(procgen::Placement)))) {
  out.status={Error::SizeOverflow,"stage memory estimate overflowed"}; return out;
 }
 if(bytes>settings.budget.max_memory_bytes) {
  out.status={Error::MemoryBudgetExceeded,"stage exceeds configured memory budget"}; return out;
 }
 for(auto& placement:scatter.placements)
  placement.position.y=detail::sample_height(terrain.terrain,mesh.mesh,placement.position.x,placement.position.z);
 out.bundle.stage_id=settings.stage_id;
 out.bundle.terrain=std::move(terrain.terrain);
 out.bundle.terrain_mesh=std::move(mesh.mesh);
 out.bundle.placements=std::move(scatter.placements);
 out.bundle.estimated_memory_bytes=bytes;
 return out;
}
studio::Result validate_stage_bundle(const StageBundle& bundle) {
 const detail::StageArithmetic arithmetic;
 if(!arithmetic) return {studio::Error::InvalidKind,"stage arithmetic unavailable"};
 if(!valid_bundle(bundle))
  return {studio::Error::InvalidKind,"stage bundle geometry or placements are inconsistent"};
 std::uint64_t bytes=0U;
 if(!add_bytes(bytes,bundle.terrain_mesh.vertices.capacity(),sizeof(procgen::MeshVertex))||
    !add_bytes(bytes,bundle.terrain_mesh.indices.capacity(),sizeof(std::uint32_t))||
    !add_bytes(bytes,bundle.terrain.heights.capacity(),sizeof(double))||
    !add_bytes(bytes,bundle.terrain.normals.capacity(),sizeof(procgen::Vec3))||
    !add_bytes(bytes,bundle.placements.capacity(),sizeof(procgen::Placement))||
    bytes>bundle.estimated_memory_bytes)
  return {studio::Error::MemoryBudgetExceeded,"stage memory estimate is below retained vector storage"};
 return {};
}
studio::Result publish_stage(const StageBundle& bundle,
 const creative::ArtifactProvenance& provenance,const std::string& content_hash,
 const std::string& storage_uri,const std::vector<studio::Studio>& studios,
 const std::vector<studio::GameProfile>& profiles,studio::SharedAssetRegistry& registry) {
 if(auto checked=validate_stage_bundle(bundle); !checked) return checked;
 if(provenance.artifact_id!=bundle.stage_id||!detail::stage_reference(provenance.generator_version)||
    !detail::stage_reference(provenance.license_id)||!detail::stage_reference(provenance.evidence_ref))
  return {studio::Error::InvalidArtifact,"stage identity or approval references are invalid"};
 if(!detail::stage_reference(content_hash)) return {studio::Error::MissingHash,"missing stage digest"};
 if(!detail::stage_reference(storage_uri)) return {studio::Error::MissingStorage,"missing stage location"};
 studio::SharedAsset asset{};
 asset.provenance=provenance;
 asset.kind=studio::AssetKind::Stage;
 asset.content_hash=content_hash;
 asset.storage_uri=storage_uri;
 asset.permitted_studios=studios;
 asset.permitted_profiles=profiles;
 asset.estimated_memory_bytes=bundle.estimated_memory_bytes;
 return registry.publish(asset);
}
} // namespace mtbx::production
