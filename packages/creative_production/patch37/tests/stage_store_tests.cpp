#include "mtbx/production/stage_asset_store.hpp"
#ifdef MTB_STAGE_PROJECT_ROUNDTRIP
#include "mtbx/production/stage_project.hpp"
#endif
#include <array>
#include <barrier>
#include <thread>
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
 constexpr auto limit=128U*1024U*1024U;
 settings.terrain.seed=0xfedcba9876543210ULL;
 auto stage=build_editable_stage(settings,pool,limit);
 if(!stage) return 3;
 auto& glb=stage.glb;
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
 // A pending import can reserve the same Windows path before its file exists.
 // A project created on a case-sensitive host must still move to Windows.
 for(const auto* alias:{"Assets/Stages/stage_7.glb",R"(Assets\Stages\stage_7.glb)",
                        "assets/stages/STAGE_7.GLB"}) {
  sim::AssetCatalog occupied;
  if(!occupied.add({42U,engine,sim::AssetKind::Stage,"pending",alias,"",sim::AssetState::Pending}))
   return 53;
  if(store_stage_glb(root,glb,registry,settings.stage_id,7U,engine,occupied)!=StoreError::AlreadyExists||
     occupied.records().size()!=1U||fs::exists(root/"Assets")) return 54;
 }
 // Each existing project engine can consume only its approved game profile.
 using Profile=studio::GameProfile;
 constexpr std::array profiles={Profile::BeatEmUpFighting,Profile::PlatformerMetroidvania,
                                Profile::SurvivalHorror,Profile::SimMake};
 for(std::size_t i=0;i<profiles.size();++i) {
  studio::SharedAssetRegistry scoped;
  if(!publish_stage(*stage.bundle,provenance,hash,relative,{studio::Studio::Game},{profiles[i]},scoped))
   return 55;
  for(const auto& descriptor:sim::engines) {
   const auto folder=tmp/("engine-"+std::to_string(i)+"-"+std::to_string(static_cast<unsigned>(descriptor.id)));
   fs::create_directory(folder);
   sim::AssetCatalog target;
   const auto result=store_stage_glb(folder,glb,scoped,settings.stage_id,7U,descriptor.id,target);
   if(i==static_cast<std::size_t>(descriptor.id)) {
    if(result!=StoreError::None||!target.find(7U)) return 56;
    const auto loaded=reopen_stage_glb(folder,*target.find(7U),pool,limit);
    if(!loaded.status||*loaded.bytes!=*glb.bytes) return 57;
   } else if(result!=StoreError::NotApproved||!target.records().empty()||!fs::is_empty(folder))
    return 58;
  }
 }
 std::error_code ec;
 const auto outside=tmp/"outside";
 fs::create_directory(outside);
 fs::create_directory_symlink(outside,root/"Assets",ec);
 if(!ec) {
  if(save()!=StoreError::InvalidRoot||!fs::is_empty(outside)) return 10;
  fs::remove(root/"Assets");
 } else std::cout<<"Directory symlink fixture unavailable\n";
 // Independent callers targeting one new file may not overwrite the winner.
 const auto race=tmp/"race";
 fs::create_directory(race);
 std::array<sim::AssetCatalog,8> catalogs{};
 std::array<StoreError,8> outcomes{};
 std::barrier start(8);
 {
  std::array<std::jthread,8> writers;
  for(std::size_t i=0;i<writers.size();++i) {
   writers[i]=std::jthread([&,i]{
    start.arrive_and_wait();
    outcomes[i]=store_stage_glb(race,glb,registry,settings.stage_id,7U,engine,catalogs[i]);
   });
  }
 }
 unsigned winners=0;
 for(std::size_t i=0;i<outcomes.size();++i) {
  if(outcomes[i]==StoreError::None) {
   ++winners;
   if(!catalogs[i].find(7U)) return 33;
   const auto recovered=reopen_stage_glb(race,*catalogs[i].find(7U),pool,limit);
   if(!recovered.status||*recovered.bytes!=*glb.bytes) return 34;
  } else if(!catalogs[i].records().empty()) return 35;
 }
 if(winners!=1U) return 36;
 for(const auto& entry:fs::directory_iterator((race/relative).parent_path()))
  if(entry.path().filename()!=fs::path(relative).filename()) return 37;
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
 auto project=std::make_unique<sim::HybridProjectSession>();
 const auto file=root/"stage.mtbx";
 if(!project->create(setup)||!sim::save_project_file(file,*project)) return 14;
 // Start an independent save through the session wrapper using an empty path slot.
 fs::remove(root/relative);
 if(save_project_stage(root/"stage.glb",*project,glb,registry,settings.stage_id,7U)||
    fs::exists(root/relative)) return 15;
 fs::create_directory(root/"stage.mtbx.tmp");
 if(save_project_stage(file,*project,glb,registry,settings.stage_id,7U).error!=ProjectStageError::SaveFailed||
    fs::exists(root/relative)||project->assets().find(7U)) return 16;
 fs::remove(root/"stage.mtbx.tmp");
 if(!save_project_stage(file,*project,glb,registry,settings.stage_id,7U)) return 29;
 project.reset();
#endif
 fs::rename(root,tmp/"moved");
 root=tmp/"moved";
#ifdef MTB_STAGE_PROJECT_ROUNDTRIP
 {
  const auto moved=root/"stage.mtbx";
  std::ifstream in(moved,std::ios::binary);
  std::string header;
  if(!std::getline(in,header)||header!="MTBHYBRID 9") return 17;
  auto restored=reopen_project_stage(moved,7U,pool,limit);
  if(!restored.project||!restored.glb.status||*restored.glb.bytes!=*glb.bytes) return 18;
  record=*restored.project->assets().find(7U);
  const auto editor=restore_editable_stage(restored.glb,record.logical_name,settings.budget,pool);
  if(!editor||editor.settings.terrain.seed!=settings.terrain.seed||
     editor.bundle->terrain.heights!=stage.bundle->terrain.heights) return 41;
  if(reopen_project_stage(moved,8U,pool,limit).project||
     reopen_project_stage(moved,7U,pool,1U).project) return 30;
  auto backup=std::make_unique<sim::HybridProjectSession>();
  if(!sim::load_project_file(root/"stage.mtbx.bak1",*backup)||backup->assets().find(7U)) return 31;
  // Create a separately approved revision and exercise the browser's borrowed
  // records across a failed save. The original must remain usable.
  auto revised=editor.settings;
  revised.stage_id="forest-stage-revision";
  ++revised.terrain.seed;
  auto next=build_editable_stage(revised,pool,limit);
  if(!next) return 44;
  auto approval=provenance;
  approval.artifact_id=revised.stage_id;
  const auto digest=stage_glb_hash(next.glb);
  if(digest==hash||!publish_stage(*next.bundle,approval,digest,stage_glb_path(9U),
     {studio::Studio::Game},{studio::GameProfile::PlatformerMetroidvania},registry)) return 45;
  const auto page=restored.project->search_assets({});
  if(page.items.size()!=1U||page.items.front()->id!=7U) return 46;
  const auto original_address=reinterpret_cast<std::uintptr_t>(page.items.front());
  const auto revise=[&] {
   return save_project_stage(moved,*restored.project,next.glb,registry,revised.stage_id,9U);
  };
  fs::create_directory(root/"stage.mtbx.tmp");
  if(revise().error!=ProjectStageError::SaveFailed||fs::exists(root/stage_glb_path(9U))||
     restored.project->assets().find(9U)) return 47;
  if(reinterpret_cast<std::uintptr_t>(restored.project->assets().find(7U))!=original_address) return 48;
  fs::remove(root/"stage.mtbx.tmp");
  if(!revise()) return 49;
  const auto previous=reopen_project_stage(root/"stage.mtbx.bak1",7U,pool,limit);
  if(!previous.project||previous.project->assets().find(9U)||*previous.glb.bytes!=*glb.bytes) return 50;
  const auto current=reopen_project_stage(moved,9U,pool,limit);
  if(!current.project||!current.project->assets().find(7U)||stage_glb_hash(current.glb)!=digest)
   return 51;
  const auto revision=restore_editable_stage(current.glb,current.project->assets().find(9U)->logical_name,
                                              settings.budget,pool);
  if(!revision||revision.settings.terrain.seed!=revised.terrain.seed||
     revision.bundle->terrain.heights!=next.bundle->terrain.heights) return 52;
  std::cout<<"Project V9 rollback, move, approved revision and previous backup verified\n";
 }
#endif
 const auto charged=pool->telemetry().total_allocated_bytes;
 {
  auto read=reopen_stage_glb(root,record,pool,glb.bytes->size());
  if(!read.status||*read.bytes!=*glb.bytes||stage_glb_hash(read)!=hash) return 19;
  const auto editable=restore_editable_stage(read,record.logical_name,settings.budget,pool);
  if(!editable||editable.glb.bytes!=read.bytes||
     editable.bundle->terrain.heights!=stage.bundle->terrain.heights) return 42;
  auto edited=editable.settings;
  ++edited.terrain.seed;
  edited.stage_id="forest-stage-v2";
  const auto next=build_editable_stage(edited,pool,limit);
  if(!next||stage_glb_hash(next.glb)==hash||
     store_stage_glb(root,next.glb,registry,edited.stage_id,8U,engine,catalog)!=StoreError::NotApproved)
   return 43;
 }
 if(pool->telemetry().total_allocated_bytes!=charged) return 20;
 if(reopen_stage_glb(root,record,pool,glb.bytes->size()-1U).status.error!=Error::MemoryBudgetExceeded) return 21;
 if(reopen_stage_glb(root,record,{},limit).status.error!=Error::SharedMemoryDenied) return 22;
 mtb::memory::UmaManagerConfig constrained{};
 constrained.platform.os_reserved_floor_bytes=constrained.platform.physical_ram_bytes-
                                              (charged+glb.bytes->size()-1U);
 if(!pool->update_platform_snapshot(constrained.platform)) return 38;
 if(reopen_stage_glb(root,record,pool,limit).status.error!=Error::SharedMemoryDenied||
    pool->telemetry().total_allocated_bytes!=charged) return 39;
 if(!pool->update_platform_snapshot(mtb::memory::UmaPlatformSnapshot{})) return 40;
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
#ifdef MTB_STAGE_PROJECT_ROUNDTRIP
 if(reopen_project_stage(root/"stage.mtbx",7U,pool,limit).project) return 32;
#endif
 fs::resize_file(root/relative,12U);
 if(reopen_stage_glb(root,record,pool,limit).status) return 26;
 fs::remove(root/relative);
 if(reopen_stage_glb(root,record,pool,limit).status) return 27;
 glb.bytes.reset();
 stage.bundle.reset();
 if(pool->telemetry().active_allocations) return 28;
 std::cout<<"Stage store passed "<<hash<<'\n';
}
