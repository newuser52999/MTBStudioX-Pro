#include "mtbx/production/stage_builder.hpp"
#include <algorithm>
#include <cstddef>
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
double sample_height(const procgen::Terrain& terrain,double x,double z) noexcept {
 const double gx=std::clamp(x/terrain.size_x,0.0,1.0)*
  static_cast<double>(terrain.samples_x-1U);
 const double gz=std::clamp(z/terrain.size_z,0.0,1.0)*
  static_cast<double>(terrain.samples_z-1U);
 const auto x0=static_cast<std::uint32_t>(gx), z0=static_cast<std::uint32_t>(gz);
 const auto x1=std::min(x0+1U,terrain.samples_x-1U);
 const auto z1=std::min(z0+1U,terrain.samples_z-1U);
 const double tx=gx-static_cast<double>(x0), tz=gz-static_cast<double>(z0);
 const auto at=[&](std::uint32_t ix,std::uint32_t iz) {
  return terrain.heights[static_cast<std::size_t>(iz)*terrain.samples_x+ix];
 };
 const double a=at(x0,z0)+(at(x1,z0)-at(x0,z0))*tx;
 const double b=at(x0,z1)+(at(x1,z1)-at(x0,z1))*tx;
 return a+(b-a)*tz;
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
  placement.position.y=sample_height(terrain.terrain,placement.position.x,placement.position.z);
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
