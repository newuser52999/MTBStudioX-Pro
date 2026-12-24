#include "mtbx/production/stage_builder.hpp"
#include <algorithm>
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
// Locate the actual generated mesh cell, not an idealized grid coordinate.
template<class Coordinate>
std::uint32_t cell_index(std::uint32_t count,double p,Coordinate coordinate) noexcept {
 std::uint32_t lo=0U, hi=count-1U;
 while(hi-lo>1U) {
  const auto mid=lo+(hi-lo)/2U;
  if(coordinate(mid)<=p) lo=mid; else hi=mid;
 }
 return lo;
}
double sample_height(const procgen::Terrain& terrain,const procgen::TerrainMesh& mesh,
 double x,double z) noexcept {
 const auto at=[&](std::uint32_t ix,std::uint32_t iz)->const procgen::Vec3& {
  return mesh.vertices[static_cast<std::size_t>(iz)*terrain.samples_x+ix].position;
 };
 const auto ix=cell_index(terrain.samples_x,x,[&](std::uint32_t i){return at(i,0U).x;});
 const auto iz=cell_index(terrain.samples_z,z,[&](std::uint32_t i){return at(0U,i).z;});
 const auto& a=at(ix,iz); const auto& b=at(ix,iz+1U);
 const auto& c=at(ix+1U,iz); const auto& d=at(ix+1U,iz+1U);
 const double u=std::clamp((x-a.x)/(c.x-a.x),0.0,1.0);
 const double v=std::clamp((z-a.z)/(b.z-a.z),0.0,1.0);
 // Mesh indices are a,b,c and c,b,d. Interpolate the shared diagonal
 // and then toward the opposite vertex; bounded lerps avoid height overflow.
 const double sum=u+v;
 if(sum<=1.0) {
  if(sum==0.0) return a.y;
  return std::lerp(a.y,std::lerp(c.y,b.y,v/sum),sum);
 }
 const double s=(1.0-u)+(1.0-v);
 if(s==0.0) return d.y;
 return std::lerp(d.y,std::lerp(b.y,c.y,(1.0-v)/s),s);
}
}
StageResult prepare_stage(const StageBuildSettings& settings) {
 StageResult out{};
 if(settings.stage_id.empty()) {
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
  placement.position.y=sample_height(terrain.terrain,mesh.mesh,placement.position.x,placement.position.z);
 out.bundle.stage_id=settings.stage_id;
 out.bundle.terrain=std::move(terrain.terrain);
 out.bundle.terrain_mesh=std::move(mesh.mesh);
 out.bundle.placements=std::move(scatter.placements);
 out.bundle.estimated_memory_bytes=bytes;
 return out;
}
studio::Result publish_stage(const StageBundle& bundle,
 const creative::ArtifactProvenance& provenance,const std::string& content_hash,
 const std::string& storage_uri,const std::vector<studio::Studio>& studios,
 const std::vector<studio::GameProfile>& profiles,studio::SharedAssetRegistry& registry) {
 if(bundle.stage_id.empty()||bundle.terrain_mesh.vertices.empty()||
    bundle.terrain_mesh.indices.empty()||bundle.terrain.samples_x<2U||
    bundle.terrain.samples_z<2U)
  return {studio::Error::InvalidKind,"stage bundle is incomplete"};
 if(provenance.artifact_id!=bundle.stage_id)
  return {studio::Error::InvalidArtifact,"provenance artifact ID must match stage ID"};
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
