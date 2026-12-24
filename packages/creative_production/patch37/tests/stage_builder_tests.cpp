#include "mtbx/production/stage_builder.hpp"
#include <cmath>
#include <iostream>
using namespace mtbx;
static production::StageBuildSettings settings() {
 production::StageBuildSettings s{}; s.stage_id="forest-stage-v1";
 s.terrain.samples_x=24; s.terrain.samples_z=20; s.terrain.size_x=100.0;
 s.terrain.size_z=80.0; s.terrain.seed=1234;
 s.scatter.requested_count=30; s.scatter.min_x=2.0; s.scatter.max_x=98.0;
 s.scatter.min_z=2.0; s.scatter.max_z=78.0; s.scatter.min_spacing=2.0;
 s.scatter.seed=9876; return s;
}
int main() {
 auto s=settings(); const auto a=production::prepare_stage(s);
 if(!a.status) return 1;
 if(a.bundle.terrain_mesh.vertices.size()!=480u||a.bundle.terrain_mesh.indices.size()!=23u*19u*6u) return 2;
 if(a.bundle.placements.empty()||a.bundle.estimated_memory_bytes==0U) return 3;
 const auto b=production::prepare_stage(s);
 if(!b.status||a.bundle.terrain.heights!=b.bundle.terrain.heights||
    a.bundle.placements.size()!=b.bundle.placements.size()) return 4;
 for(std::size_t i=0;i<a.bundle.placements.size();++i) {
  const auto& p=a.bundle.placements[i];
  if(!std::isfinite(p.position.y)||p.position.y<a.bundle.terrain_mesh.bounds.minimum.y||
     p.position.y>a.bundle.terrain_mesh.bounds.maximum.y) return 5;
  if(p.position.x<0.0||p.position.x>s.terrain.size_x||
     p.position.z<0.0||p.position.z>s.terrain.size_z) return 6;
  if(p.stable_id!=b.bundle.placements[i].stable_id||
     p.position.x!=b.bundle.placements[i].position.x||
     p.position.z!=b.bundle.placements[i].position.z) return 7;
 }
 s.stage_id.clear(); if(production::prepare_stage(s).status.error!=production::Error::MissingStageId) return 8;
 s=settings(); s.scatter.min_x=-1.0;
 if(production::prepare_stage(s).status.error!=production::Error::InvalidScatterBounds) return 9;
 s=settings(); s.budget.max_vertices=10;
 if(production::prepare_stage(s).status.error!=production::Error::VertexBudgetExceeded) return 10;
 s=settings(); s.budget.max_triangles=10;
 if(production::prepare_stage(s).status.error!=production::Error::TriangleBudgetExceeded) return 11;
 s=settings(); s.budget.max_memory_bytes=10;
 if(production::prepare_stage(s).status.error!=production::Error::MemoryBudgetExceeded) return 12;
 s=settings(); s.terrain.samples_x=1;
 if(production::prepare_stage(s).status.error!=production::Error::TerrainGenerationFailed) return 13;
 studio::SharedAssetRegistry registry;
 auto bad=production::publish_stage(a.bundle,{}, "hash","project://stage",
  {studio::Studio::Game},{studio::GameProfile::PlatformerMetroidvania},registry);
 if(bad.error!=studio::Error::InvalidArtifact) return 14;
 creative::ArtifactProvenance p{}; p.artifact_id=a.bundle.stage_id;
 p.generator_version="procgen-35+production-37"; p.license_id="project-original";
 p.license_approved=true; p.validation_passed=true; p.evidence_ref="test://stage-validation";
 p.production_approved=false;
 bad=production::publish_stage(a.bundle,p,"sha256:test","project://stage",
  {studio::Studio::Game},{studio::GameProfile::PlatformerMetroidvania},registry);
 if(bad.error!=studio::Error::InvalidArtifact) return 15;
 p.production_approved=true;
 const auto ok=production::publish_stage(a.bundle,p,"sha256:test","project://stage",
  {studio::Studio::Game,studio::Studio::Asset3D},{studio::GameProfile::PlatformerMetroidvania},registry);
 if(!ok||registry.size()!=1u) return 16;
 const auto assigned=registry.assign({"forest-stage-v1",studio::Studio::Game,
  studio::GameProfile::PlatformerMetroidvania},a.bundle.estimated_memory_bytes);
 if(!assigned) return 17;
 const auto denied=registry.assign({"forest-stage-v1",studio::Studio::Movie,
  studio::GameProfile::None},a.bundle.estimated_memory_bytes);
 if(denied.error!=studio::Error::StudioNotPermitted) return 18;
 // Sparse scatter still retains its requested allocation.
 s=settings(); s.scatter.min_spacing=1000.0;
 const auto sparse=production::prepare_stage(s);
 if(!sparse.status||sparse.bundle.placements.size()!=1U) return 19;
 const auto& bundle=sparse.bundle;
 const auto allocated=static_cast<std::uint64_t>(bundle.terrain_mesh.vertices.capacity())*sizeof(procgen::MeshVertex)+
  static_cast<std::uint64_t>(bundle.terrain_mesh.indices.capacity())*sizeof(std::uint32_t)+
  static_cast<std::uint64_t>(bundle.terrain.heights.capacity())*sizeof(double)+
  static_cast<std::uint64_t>(bundle.terrain.normals.capacity())*sizeof(procgen::Vec3)+
  static_cast<std::uint64_t>(bundle.placements.capacity())*sizeof(procgen::Placement);
 if(bundle.estimated_memory_bytes!=allocated) return 20;
 s.budget.max_memory_bytes=allocated;
 if(!production::prepare_stage(s).status) return 21;
 s.budget.max_memory_bytes=allocated-1U;
 const auto rejected=production::prepare_stage(s);
 if(rejected.status.error!=production::Error::MemoryBudgetExceeded||
    !rejected.bundle.stage_id.empty()||!rejected.bundle.terrain.heights.empty()) return 22;
 // A budget rejection must precede generator parameter evaluation.
 s=settings(); s.terrain.frequency=0.0; s.budget.max_vertices=10U;
 if(production::prepare_stage(s).status.error!=production::Error::VertexBudgetExceeded) return 23;
 s=settings(); s.terrain.frequency=0.0; s.budget.max_triangles=10U;
 if(production::prepare_stage(s).status.error!=production::Error::TriangleBudgetExceeded) return 24;
 s=settings(); s.terrain.frequency=0.0; s.budget.max_memory_bytes=10U;
 if(production::prepare_stage(s).status.error!=production::Error::MemoryBudgetExceeded) return 25;
 s=settings(); s.terrain.samples_x=0xffffffffU; s.terrain.samples_z=0xffffffffU;
 if(production::prepare_stage(s).status.error!=production::Error::TerrainGenerationFailed) return 26;
 s=settings(); s.scatter.requested_count=4097U;
 if(production::prepare_stage(s).status.error!=production::Error::ScatterGenerationFailed) return 27;
 std::cout<<"stage_builder_tests: 27 numbered checks passed\n"; return 0;
}
