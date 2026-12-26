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
// Independent oracle: intersect the vertical line with emitted indexed triangles.
static bool on_mesh(const production::StageBundle& bundle,const procgen::Placement& placement) {
 const auto& mesh=bundle.terrain_mesh;
 const auto& p=placement.position;
 for(std::size_t i=0;i<mesh.indices.size();i+=3U) {
  const auto& a=mesh.vertices[mesh.indices[i]].position;
  const auto& b=mesh.vertices[mesh.indices[i+1U]].position;
  const auto& c=mesh.vertices[mesh.indices[i+2U]].position;
  const double bx=b.x-a.x,bz=b.z-a.z,cx=c.x-a.x,cz=c.z-a.z;
  const double px=p.x-a.x,pz=p.z-a.z;
  const double det=bx*cz-bz*cx;
  const double w1=(px*cz-pz*cx)/det,w2=(bx*pz-bz*px)/det;
  const double w0=1.0-w1-w2;
  if(w0>=-1e-12&&w1>=-1e-12&&w2>=-1e-12) {
   const double expected=w0*a.y+w1*b.y+w2*c.y;
   if(std::abs(expected-p.y)<=1e-10*(1.0+std::abs(expected))) return true;
  }
 }
 return false;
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
 const std::vector<studio::Studio> studios{studio::Studio::Game,studio::Studio::Asset3D,
  studio::Studio::Animation,studio::Studio::Movie,studio::Studio::Simulation};
 studio::SharedAssetRegistry shared;
 if(!production::publish_stage(a.bundle,p,"sha256:test","project://stage",
    studios,{studio::GameProfile::PlatformerMetroidvania},shared)) return 56;
 for(const auto target:studios) {
  const studio::Assignment assignment{a.bundle.stage_id,target,target==studio::Studio::Game?
   studio::GameProfile::PlatformerMetroidvania:studio::GameProfile::None};
  if(!shared.assign(assignment,a.bundle.estimated_memory_bytes)) return 57;
  if(shared.assign(assignment,a.bundle.estimated_memory_bytes-1U).error!=
     studio::Error::MemoryBudgetExceeded) return 58;
 }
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
 // Check the rendered triangles, including both halves of each cell.
 for(const auto& placement:a.bundle.placements)
  if(!on_mesh(a.bundle,placement)) return 28;
 for(std::uint64_t seed=0;seed<32U;++seed) {
  s=settings(); s.terrain.samples_x=2U; s.terrain.samples_z=2U;
  s.scatter.min_x=0.0; s.scatter.max_x=s.terrain.size_x;
  s.scatter.min_z=0.0; s.scatter.max_z=s.terrain.size_z;
  s.scatter.requested_count=64U; s.scatter.min_spacing=0.0;
  s.terrain.seed=seed; s.scatter.seed=seed;
  const auto single=production::prepare_stage(s);
  if(!single.status||single.bundle.placements.size()!=64U) return 29;
  for(const auto& placement:single.bundle.placements)
   if(!on_mesh(single.bundle,placement)) return 30;
 }
 // Mutated public bundles must not bypass validation or budget accounting.
 studio::SharedAssetRegistry fresh;
 const auto publish=[&](const production::StageBundle& candidate) {
  return production::publish_stage(candidate,p,"sha256:test","project://stage",
   {studio::Studio::Game},{studio::GameProfile::PlatformerMetroidvania},fresh);
 };
 auto malformed=a.bundle;
 malformed.terrain.heights.pop_back();
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 31;
 malformed=a.bundle; malformed.terrain_mesh.indices[0]=0xffffffffU;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 32;
 malformed=a.bundle; malformed.terrain_mesh.indices[0]=1U;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 33;
 malformed=a.bundle; malformed.terrain_mesh.vertices[0].position.y=std::nan("");
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 34;
 malformed=a.bundle; malformed.terrain_mesh.vertices[1].position.x=0.0;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 35;
 malformed=a.bundle; malformed.terrain_mesh.bounds.maximum.y+=1.0;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 36;
 malformed=a.bundle; malformed.placements[0].position.x=-1.0;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 37;
 malformed=a.bundle; malformed.placements[0].position.y+=1.0;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 38;
 malformed=a.bundle; malformed.estimated_memory_bytes=0U;
 if(publish(malformed).error!=studio::Error::MemoryBudgetExceeded||fresh.size()!=0U) return 39;
 malformed=a.bundle; malformed.placements.reserve(10000U);
 if(publish(malformed).error!=studio::Error::MemoryBudgetExceeded||fresh.size()!=0U) return 40;
 malformed=a.bundle; malformed.terrain.samples_x=0xffffffffU;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 41;
 malformed=a.bundle; malformed.terrain_mesh.vertices[0].normal.x=std::nan("");
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 42;
 malformed=a.bundle; malformed.terrain_mesh.vertices[0].u=2.0;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 43;
 malformed=a.bundle; malformed.placements[1].stable_id=malformed.placements[0].stable_id;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 46;
 malformed=a.bundle; malformed.terrain_mesh.vertices[0].u=0.5;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 47;
 malformed=a.bundle; malformed.terrain_mesh.vertices.back().v=0.5;
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 48;
 // Matching copies alone are insufficient when the normal is malformed.
 for(const auto normal:{procgen::Vec3{},procgen::Vec3{0.0,-1.0,0.0},
                        procgen::Vec3{0.0,1.5,0.0},procgen::Vec3{1e250,1.0,0.0}}) {
  malformed=a.bundle;
  malformed.terrain_mesh.vertices[0].normal=malformed.terrain.normals[0]=normal;
  if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 49;
 }
 // A shifted interior column still looks monotonic, but is no longer at u*width.
 malformed=a.bundle;
 for(std::size_t i=1;i<malformed.terrain_mesh.vertices.size();i+=malformed.terrain.samples_x)
  malformed.terrain_mesh.vertices[i].position.x*=0.75;
 malformed.placements.clear();
 if(publish(malformed).error!=studio::Error::InvalidKind||fresh.size()!=0U) return 50;
 if(!publish(a.bundle)||fresh.size()!=1U) return 44;
 if(fresh.assign({a.bundle.stage_id,studio::Studio::Game,studio::GameProfile::PlatformerMetroidvania},
                 a.bundle.estimated_memory_bytes-1U).error!=studio::Error::MemoryBudgetExceeded) return 45;
 for(const auto& invalid:{std::string("    "),std::string("a\0b",3),std::string("x\ny")}) {
  auto incorrect=settings();
  incorrect.stage_id=invalid;
  if(production::plan_stage(incorrect).status.error!=production::Error::MissingStageId) return 51;
  studio::SharedAssetRegistry empty;
  const auto submit=[&](const creative::ArtifactProvenance& evidence,
                        const std::string& digest,const std::string& path) {
   return production::publish_stage(a.bundle,evidence,digest,path,{studio::Studio::Game},
             {studio::GameProfile::PlatformerMetroidvania},empty);
  };
  auto changed=p;
  changed.evidence_ref=invalid;
  if(submit(changed,"hash","path")) return 52;
  changed=p; changed.generator_version=invalid;
  if(submit(changed,"hash","path")) return 53;
  changed=p; changed.license_id=invalid;
  if(submit(changed,"hash","path")) return 54;
  if(submit(p,invalid,"path")||submit(p,"hash",invalid)||empty.size()!=0U) return 55;
 }
 std::cout<<"stage_builder_tests: 58 numbered checks passed\n"; return 0;
}
