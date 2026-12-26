#include "mtbx/production/stage_asset_store.hpp"
#include "mtbx/production/stage_draw.hpp"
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
 // Make the first hash in the process concurrent. Warming up the digest
 // provider before starting the workers would miss initialization races.
 std::array<std::string,12> first_hashes{};
 {
  std::barrier gate(12);
  std::array<std::jthread,12> readers;
  for(std::size_t i=0;i<readers.size();++i) {
   readers[i]=std::jthread([&,i] {
    gate.arrive_and_wait();
    first_hashes[i]=stage_glb_hash(glb);
   });
  }
 }
 const auto hash=stage_glb_hash(glb);
 for(const auto& result:first_hashes) if(result!=hash) return 92;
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
  return publish_editable_stage(stage,provenance,digest,7U,{studio::Studio::Game},
   {studio::GameProfile::PlatformerMetroidvania},registry);
 };
 sim::AssetCatalog catalog;
 auto save=[&] {
  return store_stage_glb(root,glb,registry,settings.stage_id,7U,engine,catalog);
 };
 if(publish(hash)||save()!=StoreError::NotApproved||fs::exists(root/"Assets")) return 5;
 provenance.production_approved=true;
 {
  auto other=settings;
  ++other.terrain.seed;
  const auto alternate=build_editable_stage(other,pool,limit);
  if(!alternate||publish(stage_glb_hash(alternate.glb))) return 80;
  const auto rejected_stage=[&](const EditableStage& candidate,const std::string& digest) {
   return !publish_editable_stage(candidate,provenance,digest,7U,{studio::Studio::Game},
            {studio::GameProfile::PlatformerMetroidvania},registry)&&registry.size()==0U;
  };
  auto mixed=stage;
  mixed.glb=alternate.glb;
  if(!rejected_stage(mixed,stage_glb_hash(mixed.glb))) return 81;
  mixed=stage; mixed.bundle=alternate.bundle;
  if(!rejected_stage(mixed,hash)) return 82;
  mixed=stage; ++mixed.settings.scatter.seed;
  if(!rejected_stage(mixed,hash)) return 83;
  mixed=stage; mixed.settings.budget.max_vertices=1U;
  if(validate_editable_stage(mixed).error!=Error::VertexBudgetExceeded||
     !rejected_stage(mixed,hash)||prepare_stage_draw(mixed,pool).packet) return 84;
  if(publish_editable_stage(stage,provenance,hash,0U,{studio::Studio::Game},
      {studio::GameProfile::PlatformerMetroidvania},registry)||registry.size()!=0U) return 85;
 }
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
  if(!publish_editable_stage(stage,provenance,hash,7U,{studio::Studio::Game},{profiles[i]},scoped))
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
 {
  const auto folder=tmp/"stage-backup";
  fs::create_directory(folder);
  const auto prior=pool->telemetry().total_allocated_bytes;
  const auto size=glb.bytes->size();
  auto wrong=record;
  wrong.content_hash.back()=wrong.content_hash.back()=='0'?'1':'0';
  if(copy_verified_stage_glb(root,folder,wrong,pool,limit)!=StoreError::InvalidStoredAsset||
     copy_verified_stage_glb(root,folder,record,pool,size-1U)!=StoreError::MemoryBudgetExceeded||
     copy_verified_stage_glb(root,"relative",record,pool,limit)!=StoreError::InvalidRoot||
     !fs::is_empty(folder)) return 103;
  mtb::memory::UmaManagerConfig tight;
  tight.platform.os_reserved_floor_bytes=tight.platform.physical_ram_bytes-prior-size+1U;
  if(!pool->update_platform_snapshot(tight.platform)||
     copy_verified_stage_glb(root,folder,record,pool,size)!=StoreError::SharedMemoryDenied||
     !fs::is_empty(folder)) return 104;
  --tight.platform.os_reserved_floor_bytes;
  if(!pool->update_platform_snapshot(tight.platform)||
     copy_verified_stage_glb(root,folder,record,pool,size)!=StoreError::None||
     pool->telemetry().total_allocated_bytes!=prior) return 105;
  if(!pool->update_platform_snapshot({})) return 106;
  const auto empty=tmp/"recovered-stage";
  fs::create_directory(empty);
  std::array<StoreError,8> writes{};
  std::barrier writers_ready(8);
  {
   std::array<std::jthread,8> restores;
   for(std::size_t i=0;i<restores.size();++i) restores[i]=std::jthread([&,i] {
    writers_ready.arrive_and_wait();
    writes[i]=copy_verified_stage_glb(folder,empty,record,pool,limit);
   });
  }
  unsigned won=0;
  for(auto status:writes) {
   if(status==StoreError::None) ++won;
   else if(status!=StoreError::AlreadyExists&&status!=StoreError::WriteFailed) return 107;
  }
  if(won!=1U||!reopen_stage_draw(empty,record,settings.budget,pool,limit).packet) return 108;
  if(pool->telemetry().total_allocated_bytes!=prior) return 110;
  const auto existing=fs::last_write_time(empty/record.relative_source);
  fs::resize_file(folder/record.relative_source,24U);
  if(copy_verified_stage_glb(folder,empty,record,pool,limit)!=StoreError::InvalidStoredAsset||
     fs::last_write_time(empty/record.relative_source)!=existing||
     copy_verified_stage_glb(empty,folder,record,pool,limit)!=StoreError::AlreadyExists||
     fs::file_size(folder/record.relative_source)!=24U||pool->telemetry().total_allocated_bytes!=prior)
   return 109;
 }
 if(record.content_hash!=hash||record.relative_source!=relative||record.kind!=sim::AssetKind::Stage) return 13;
 // Simulate restart after file placement, before persisting the catalog.
 const auto original_time=fs::last_write_time(root/relative);
 {
  sim::AssetCatalog restarted;
  const auto held=pool->telemetry().total_allocated_bytes;
  if(store_stage_glb(root,glb,registry,settings.stage_id,7U,engine,restarted)!=StoreError::AlreadyExists)
   return 72;
  const auto attach=[&](const studio::SharedAssetRegistry& source,sim::EngineId target,
                        const auto& manager,std::uint64_t cap) {
   return reattach_stage_glb(root,source,settings.stage_id,7U,target,restarted,manager,cap);
  };
  if(attach({},engine,pool,limit)!=StoreError::NotApproved||
     attach(registry,sim::EngineId::Fighting,pool,limit)!=StoreError::NotApproved||
     attach(registry,engine,nullptr,limit)!=StoreError::SharedMemoryDenied||
     attach(registry,engine,pool,glb.bytes->size()-1U)!=StoreError::MemoryBudgetExceeded||
     !restarted.records().empty()) return 73;
  if(attach(registry,engine,pool,glb.bytes->size())!=StoreError::None||
     !restarted.find(7U)||restarted.find(7U)->content_hash!=hash||
     attach(registry,engine,pool,limit)!=StoreError::AlreadyExists||
     fs::last_write_time(root/relative)!=original_time||
     pool->telemetry().total_allocated_bytes!=held) return 74;
 }
#ifdef MTB_STAGE_PROJECT_ROUNDTRIP
 sim::ProjectSetup setup;
 setup.project_name="V9E stage";
 setup.engine=engine;
 setup.physics=mtb::stage::PhysicsProvider::None;
 auto project=std::make_unique<sim::HybridProjectSession>();
 const auto file=root/"stage.mtbx";
 if(!project->create(setup)||!sim::save_project_file(file,*project)) return 14;
 {
  const auto retry=root/"resume.mtbx";
  fs::copy_file(file,retry);
  auto reopened=std::make_unique<sim::HybridProjectSession>();
  if(!sim::load_project_file(retry,*reopened)) return 75;
  const auto resume=[&] {
   return resume_project_stage(retry,*reopened,registry,settings.stage_id,7U,pool,limit);
  };
  fs::create_directory(root/"resume.mtbx.tmp");
  if(resume().error!=ProjectStageError::SaveFailed||reopened->assets().find(7U)||
     fs::last_write_time(root/relative)!=original_time) return 76;
  fs::remove(root/"resume.mtbx.tmp");
  if(!resume()||resume().store_error!=StoreError::AlreadyExists) return 77;
  const auto retry_open=reopen_project_stage(retry,7U,pool,limit);
  if(!retry_open.project||*retry_open.glb.bytes!=*glb.bytes||
     fs::last_write_time(root/relative)!=original_time) return 78;
 }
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
  if(digest==hash||!publish_editable_stage(next,approval,digest,9U,
     {studio::Studio::Game},{studio::GameProfile::PlatformerMetroidvania},registry)) return 45;
  const auto page=restored.project->search_assets({});
  if(page.items.size()!=1U||page.items.front()->id!=7U) return 46;
  const auto original_address=reinterpret_cast<std::uintptr_t>(page.items.front());
  const auto revise=[&] {
   return save_project_stage(moved,*restored.project,next.glb,registry,revised.stage_id,9U);
  };
  // A writer may throw before publication or while updating runtime state
  // after replacement. The live borrowed rows must survive either case.
  {
   auto& live=restored.project->assets();
   auto pending=live;
   if(store_stage_glb(root,next.glb,registry,revised.stage_id,9U,engine,pending)!=StoreError::None)
    return 87;
   const auto saved=root/"exception.mtbx";
   struct WriterFailure {};
   for(bool after:{false,true}) {
    try {
     (void)detail::save_staged_catalog(live,pending,[&]()->bool {
      if(!live.find(9U)) return false;
      if(after&&!sim::save_project_file(saved,*restored.project)) return false;
      throw WriterFailure{};
     });
     return 88;
    } catch(const WriterFailure&) {}
    if(live.find(9U)||!pending.find(9U)||
       reinterpret_cast<std::uintptr_t>(live.find(7U))!=original_address||
       fs::exists(saved)!=after||!fs::exists(root/stage_glb_path(9U))) return 89;
   }
   const auto published=reopen_project_stage(saved,9U,pool,limit);
   if(!published.project||stage_glb_hash(published.glb)!=digest) return 90;
   if(!fs::remove(saved)||!fs::remove(root/stage_glb_path(9U))) return 91;
  }
  auto& points=restored.project->stage_checkpoints();
  if(!points.add(42U,12.25,31.5)||!points.activate(42U)) return 59;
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
  const auto expected=*current.project->assets().find(9U);
  const auto primary=root/"recovery.mtbx";
  const auto first=root/"recovery.mtbx.bak1";
  const auto second=root/"recovery.mtbx.bak2";
  const auto interrupted=root/"recovery.mtbx.tmp.interrupted.3.mtbx";
  const auto autosave=root/"recovery.mtbx.autosave.mtbx";
  // A readable primary without the revision, then a damaged backup.
  fs::copy_file(root/"stage.mtbx.bak1",primary);
  { std::ofstream truncated(first); truncated<<"MTBHYBRID 9\n"; }
  fs::copy_file(moved,second);
  const auto recover=[&](unsigned count,bool automatic=false) {
   return recover_project_stage(primary,expected,pool,limit,count,automatic);
  };
  if(recover(1U)||recover(21U)||reopen_project_stage(primary,9U,pool,limit).project) return 60;
  const auto baseline=pool->telemetry().total_allocated_bytes;
  {
   const auto rescued=recover(2U);
   if(!rescued||rescued.source!=second||*rescued.opened.glb.bytes!=*next.glb.bytes) return 61;
   mtb::stage::CheckpointState point;
   if(!rescued.opened.project->stage_checkpoints().active(point)||
      point.id!=42U||point.x!=12.25||point.y!=31.5) return 62;
   const auto replay=restore_editable_stage(rescued.opened.glb,expected.logical_name,settings.budget,pool);
   if(!replay||replay.bundle->terrain.heights!=next.bundle->terrain.heights) return 63;
  }
  auto wrong=expected;
  wrong.logical_name="unrelated";
  if(recover_project_stage(primary,wrong,pool,limit)) return 64;
  wrong=expected;
  wrong.content_hash=hash;
  if(recover_project_stage(primary,wrong,pool,limit)) return 65;
  if(recover_project_stage(primary,expected,pool,1U).opened.glb.status.error!=Error::MemoryBudgetExceeded||
     recover_project_stage(primary,expected,{},limit).opened.glb.status.error!=Error::SharedMemoryDenied)
   return 66;
  fs::copy_file(moved,autosave);
  if(recover(2U).source!=second||recover(2U,true).source!=autosave) return 67;
  fs::rename(second,interrupted);
  if(recover(0U).source!=interrupted) return 68;
  fs::remove(interrupted);
  fs::create_symlink(moved,second,ec);
  if(!ec) {
   if(recover(2U)) return 69;
   fs::remove(second);
  }
  // Archive only the known revision. Preserve every existing file on
  // collision, including one which no longer matches its review digest.
  const auto archive=tmp/"archive";
  fs::create_directory(archive);
  const auto snapshot_time=fs::last_write_time(moved);
  const auto back_up=[&]{
   return copy_verified_stage_glb(root,archive,expected,pool,limit);
  };
  const auto put_back=[&]{
   return copy_verified_stage_glb(archive,root,expected,pool,limit);
  };
  if(back_up()!=StoreError::None||back_up()!=StoreError::AlreadyExists||
     put_back()!=StoreError::AlreadyExists||pool->telemetry().total_allocated_bytes!=baseline)
   return 97;
  // A valid catalog cannot repair a damaged physical asset. In particular
  // do not replace the current session with the failed recovery candidate.
  fs::resize_file(root/stage_glb_path(9U),12U);
  const auto missing=recover(2U,true);
  if(missing||missing.opened.project||missing.opened.glb.bytes||!missing.source.empty()||
     !restored.project->assets().find(9U)||points.active_id()!=42U||
     pool->telemetry().total_allocated_bytes!=baseline) return 70;
  if(reopen_project_stage(primary,9U,pool,limit).project||!fs::exists(autosave)) return 71;
  if(put_back()!=StoreError::AlreadyExists||fs::file_size(root/expected.relative_source)!=12U)
   return 98;
  if(!fs::remove(root/expected.relative_source)||put_back()!=StoreError::None||
     fs::last_write_time(moved)!=snapshot_time) return 99;
  {
   const auto repaired=reopen_project_stage(moved,9U,pool,limit);
   if(!repaired.project||!repaired.glb.status||stage_glb_hash(repaired.glb)!=digest||
      repaired.project->stage_checkpoints().active_id()!=42U) return 100;
   const auto preview=prepare_saved_stage_draw(repaired.glb,revised.budget,pool);
   if(!preview.packet||preview.packet->backing!=repaired.glb.bytes) return 101;
  }
  if(pool->telemetry().total_allocated_bytes!=baseline) return 102;
  std::cout<<"Exact stage recovery, checkpoint, autosave and interrupted write checks passed\n";
  std::cout<<"Project V9 rollback, move, approved revision and previous backup verified\n";
 }
#endif
 const auto charged=pool->telemetry().total_allocated_bytes;
 {
  const auto saved=reopen_stage_draw(root,record,settings.budget,pool,limit);
  if(!saved.packet||*saved.packet->backing!=*glb.bytes||
     saved.packet->markers.size()!=stage.bundle->placements.size()) return 93;
  if(reopen_stage_draw(root,record,settings.budget,pool,glb.bytes->size()-1U).packet) return 94;
  auto wrong=record;
  wrong.content_hash.back()=wrong.content_hash.back()=='0'?'1':'0';
  if(reopen_stage_draw(root,wrong,settings.budget,pool,limit).packet) return 95;
 }
 if(pool->telemetry().total_allocated_bytes!=charged) return 96;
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
 bad.content_hash[7]='z';
 if(reopen_stage_glb(root,bad,{},limit).status.error!=Error::InvalidBundle) return 86;
 bad=record;
 bad.relative_source="../stage_7.glb";
 if(reopen_stage_glb(root,bad,pool,limit).status) return 23;
 bad=record; bad.state=sim::AssetState::Pending;
 if(reopen_stage_glb(root,bad,pool,limit).status) return 24;
 {
  std::ofstream damaged(root/relative,std::ios::binary);
  damaged.write(reinterpret_cast<const char*>(changed.bytes->data()),static_cast<std::streamsize>(changed.bytes->size()));
 }
 if(reopen_stage_glb(root,record,pool,limit).status||pool->telemetry().total_allocated_bytes!=charged) return 25;
 sim::AssetCatalog rejected;
 const auto reject_file=[&] {
  return reattach_stage_glb(root,registry,settings.stage_id,7U,engine,rejected,pool,limit)==
         StoreError::InvalidStoredAsset&&rejected.records().empty()&&
         pool->telemetry().total_allocated_bytes==charged;
 };
 if(!reject_file()) return 79;
#ifdef MTB_STAGE_PROJECT_ROUNDTRIP
 if(reopen_project_stage(root/"stage.mtbx",7U,pool,limit).project) return 32;
#endif
 fs::resize_file(root/relative,12U);
 if(reopen_stage_glb(root,record,pool,limit).status||!reject_file()) return 26;
 fs::remove(root/relative);
 if(reopen_stage_glb(root,record,pool,limit).status||!reject_file()||fs::exists(root/relative)) return 27;
 glb.bytes.reset();
 stage.bundle.reset();
 if(pool->telemetry().active_allocations) return 28;
 std::cout<<"Stage store passed "<<hash<<'\n';
}
