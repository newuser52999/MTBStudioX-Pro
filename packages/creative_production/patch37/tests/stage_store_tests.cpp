#include "mtbx/production/stage_asset_store.hpp"
#ifdef MTB_STAGE_PROJECT_ROUNDTRIP
#include "Core/hybrid_project_persistence.hpp"
#endif
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs=std::filesystem;
namespace sim=mtb::sim_make;
namespace studio=mtbx::studio;
using namespace mtbx::production;

struct Scratch {
 fs::path dir;
 ~Scratch() { std::error_code ec; fs::remove_all(dir,ec); }
};

int main() {
 const auto unique=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
 const auto tmp=fs::temp_directory_path()/("mtb-v9e-"+unique);
 if(!fs::create_directory(tmp)) return 1;
 Scratch cleanup{tmp};
 auto root=tmp/"project";
 fs::create_directory(root);
 auto pool=std::make_shared<mtb::memory::MtbUmaMemoryManager>();
 if(!pool->initialize({})) return 2;
 StageBuildSettings settings;
 settings.stage_id="forest-stage";
 auto stage=prepare_resident_stage(settings,pool);
 if(!stage.status) return 3;
 constexpr auto limit=128U*1024U*1024U;
 auto glb=stage_terrain_glb(*stage.bundle,pool,limit);
 const auto hash=stage_glb_hash(glb);
 if(hash.size()!=71U||hash.substr(0,7)!="sha256:") return 4;
 const auto relative=stage_glb_path(7U);
 const auto engine=sim::EngineId::Platformer;
 studio::SharedAssetRegistry registry;
 mtbx::creative::ArtifactProvenance provenance;
 provenance.artifact_id=settings.stage_id;
 provenance.generator_version="test";
 provenance.license_id="test-only";
 provenance.validation_passed=provenance.license_approved=true;
 provenance.evidence_ref="fixture";
 auto publish=[&](const std::string& digest) {
  return publish_stage(*stage.bundle,provenance,digest,relative,{studio::Studio::Game},
   {studio::GameProfile::PlatformerMetroidvania},registry);
 };
 sim::AssetCatalog catalog;
 auto save=[&] {
  return store_stage_glb(root,glb,registry,settings.stage_id,7U,engine,catalog);
 };
 if(publish(hash)||save()!=StoreError::NotApproved||fs::exists(root/"Assets")) return 5;
 provenance.production_approved=true;
 if(!publish(hash)) return 6;
 if(store_stage_glb(root,glb,registry,settings.stage_id,7U,sim::EngineId::Fighting,catalog)!=
    StoreError::NotApproved) return 7;
 if(store_stage_glb(root,glb,registry,settings.stage_id,8U,engine,catalog)!=StoreError::NotApproved) return 8;
 auto altered=*glb.bytes;
 altered.back()^=1U;
 StagedGlb changed{{},std::make_shared<const std::vector<unsigned char>>(std::move(altered))};
 if(store_stage_glb(root,changed,registry,settings.stage_id,7U,engine,catalog)!=StoreError::NotApproved||
    !catalog.records().empty()) return 9;
 std::error_code ec;
 const auto outside=tmp/"outside";
 fs::create_directory(outside);
 fs::create_directory_symlink(outside,root/"Assets",ec);
 if(!ec) {
  if(save()!=StoreError::InvalidRoot||!fs::is_empty(outside)) return 10;
  fs::remove(root/"Assets");
 } else std::cout<<"Directory symlink fixture unavailable\n";
 fs::create_directories((root/relative).parent_path());
 { std::ofstream sentinel(root/relative); sentinel<<"keep"; }
 if(save()!=StoreError::AlreadyExists||fs::file_size(root/relative)!=4U||catalog.find(7U)) return 11;
 fs::remove(root/relative);
 if(save()!=StoreError::None||!catalog.find(7U)||save()!=StoreError::AlreadyExists) return 12;
 auto record=*catalog.find(7U);
 if(record.content_hash!=hash||record.relative_source!=relative||record.kind!=sim::AssetKind::Stage) return 13;
#ifdef MTB_STAGE_PROJECT_ROUNDTRIP
 sim::ProjectSetup setup;
 setup.project_name="V9E stage";
 setup.engine=engine;
 setup.physics=mtb::stage::PhysicsProvider::None;
 sim::HybridProjectSession project;
 if(!project.create(setup)||!project.add_asset(record)) return 14;
 std::ofstream out(root/"stage.mtb",std::ios::binary);
 if(!sim::save_project(out,project)) return 15;
 out.close();
 if(!out) return 16;
#endif
 fs::rename(root,tmp/"moved");
 root=tmp/"moved";
#ifdef MTB_STAGE_PROJECT_ROUNDTRIP
 sim::HybridProjectSession restored;
 std::ifstream in(root/"stage.mtb",std::ios::binary);
 std::string header;
 if(!std::getline(in,header)||header!="MTBHYBRID 9") return 17;
 in.seekg(0);
 if(!sim::load_project(in,restored)||!restored.assets().find(7U)) return 18;
 record=*restored.assets().find(7U);
 std::cout<<"Project V9 saved, moved and reloaded\n";
#endif
 const auto charged=pool->telemetry().total_allocated_bytes;
 {
  auto read=reopen_stage_glb(root,record,pool,glb.bytes->size());
  if(!read.status||*read.bytes!=*glb.bytes||stage_glb_hash(read)!=hash) return 19;
 }
 if(pool->telemetry().total_allocated_bytes!=charged) return 20;
 if(reopen_stage_glb(root,record,pool,glb.bytes->size()-1U).status.error!=Error::MemoryBudgetExceeded) return 21;
 if(reopen_stage_glb(root,record,{},limit).status.error!=Error::SharedMemoryDenied) return 22;
 auto bad=record;
 bad.relative_source="../stage_7.glb";
 if(reopen_stage_glb(root,bad,pool,limit).status) return 23;
 bad=record; bad.state=sim::AssetState::Pending;
 if(reopen_stage_glb(root,bad,pool,limit).status) return 24;
 {
  std::ofstream damaged(root/relative,std::ios::binary);
  damaged.write(reinterpret_cast<const char*>(changed.bytes->data()),static_cast<std::streamsize>(changed.bytes->size()));
 }
 if(reopen_stage_glb(root,record,pool,limit).status||pool->telemetry().total_allocated_bytes!=charged) return 25;
 fs::resize_file(root/relative,12U);
 if(reopen_stage_glb(root,record,pool,limit).status) return 26;
 fs::remove(root/relative);
 if(reopen_stage_glb(root,record,pool,limit).status) return 27;
 glb.bytes.reset();
 stage.bundle.reset();
 if(pool->telemetry().active_allocations) return 28;
 std::cout<<"Stage store passed "<<hash<<'\n';
}
