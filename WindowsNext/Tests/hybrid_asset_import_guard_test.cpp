// AssetImportPipeline commits a decode only to the record it started for.
// Before this guard a result was written to whatever asset held the id when
// it was polled (a replaced project, or a record removed and added again),
// and a decoder hash over 128 characters left the record Pending for good
// with poll() reporting nothing.
//
// The real HybridProjectSession needs <windows.h>, so this test runs the
// pipeline over a project with the same asset surface (open, setup,
// add_asset, assets, create). hybrid_asset_pipeline_test repeats the
// replaced-project case with the real session on Windows.
#include "../Source/Core/hybrid_asset_pipeline.hpp"
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace mtb;
using Image=std::vector<std::uint8_t>;

// Mirrors HybridProjectSession's asset calls: create() replaces the catalog,
// add_asset() refuses a closed project or another engine.
class TestProject {
 bool open_=false;
 sim_make::ProjectSetup setup_{};
 sim_make::AssetCatalog assets_{};
public:
 bool create(const sim_make::ProjectSetup& setup){setup_=setup;assets_=sim_make::AssetCatalog{};open_=true;return true;}
 void close(){open_=false;assets_=sim_make::AssetCatalog{};}
 bool open()const{return open_;}
 const sim_make::ProjectSetup& setup()const{return setup_;}
 bool add_asset(const sim_make::AssetRecord& asset){
  if(!open_||asset.engine!=setup_.engine)return false;
  return assets_.add(asset);
 }
 sim_make::AssetCatalog& assets(){return assets_;}
};
using Pipeline=hybrid::AssetImportPipeline<Image,TestProject>;

static int failures=0;
static void check(bool ok,const char* what){
 if(!ok){++failures;std::fprintf(stderr,"FAIL: %s\n",what);}
}

static sim_make::ProjectSetup setup_for(const char* name){
 sim_make::ProjectSetup setup;setup.project_name=name;
 setup.engine=sim_make::EngineId::Fighting;
 return setup;
}
static sim_make::AssetRecord record(std::uint64_t id,const char* source,
                                    sim_make::AssetKind kind=sim_make::AssetKind::Background){
 return {id,sim_make::EngineId::Fighting,kind,"Import "+std::to_string(id),source,"",
         sim_make::AssetState::Pending};
}
// Waits until the job has finished, then polls exactly once.
static bool settle(Pipeline& pipeline,hybrid::AssetImportCompletion<Image>& out){
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
 while(std::chrono::steady_clock::now()<deadline){
  if(pipeline.poll(out))return true;
  if(!pipeline.busy())return false;
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 }
 return false;
}
static auto decoded(Image image,std::string hash){
 return [image=std::move(image),hash=std::move(hash)]{
  return hybrid::DecodedAsset<Image>{image,hash};
 };
}

int main(){
 // 1. Ordinary import still commits.
 {
  TestProject project;
  check(project.create(setup_for("Normal")),"1 create");
  Pipeline pipeline;
  check(pipeline.start(project,record(5,"Assets/import_5.png"),decoded({1,2},"fnv:5")),"1 start");
  hybrid::AssetImportCompletion<Image> done;
  check(settle(pipeline,done),"1 completes");
  const auto* item=project.assets().find(5);
  check(done.id==5&&done.state==sim_make::AssetState::Imported&&done.image&&
        *done.image==Image({1,2}),"1 completion");
  check(item&&item->state==sim_make::AssetState::Imported&&item->content_hash=="fnv:5","1 catalog");
  check(!pipeline.busy(),"1 idle");
 }
 // 2. Project replaced while decoding; the new project has its own asset 5.
 {
  TestProject project;
  check(project.create(setup_for("First")),"2 create");
  Pipeline pipeline;
  check(pipeline.start(project,record(5,"Assets/import_5.png"),decoded({9},"fnv:old")),"2 start");
  check(project.create(setup_for("Second")),"2 replace");
  auto other=record(5,"Assets/hero.png",sim_make::AssetKind::Character);
  other.state=sim_make::AssetState::Imported;other.content_hash="fnv:hero";
  check(project.add_asset(other),"2 other asset");
  hybrid::AssetImportCompletion<Image> done;
  check(!settle(pipeline,done),"2 stale result dropped");
  const auto* item=project.assets().find(5);
  check(item&&item->kind==sim_make::AssetKind::Character&&item->content_hash=="fnv:hero"&&
        item->state==sim_make::AssetState::Imported,"2 other asset untouched");
  check(!pipeline.busy(),"2 idle");
  // The pipeline is usable again afterwards.
  check(pipeline.start(project,record(6,"Assets/import_6.png"),decoded({3},"fnv:6")),"2 restart");
  check(settle(pipeline,done)&&done.id==6&&project.assets().find(6)->state==sim_make::AssetState::Imported,
        "2 next import commits");
 }
 // 3. Same project, record removed and a different one added under the id.
 {
  TestProject project;
  check(project.create(setup_for("Reused id")),"3 create");
  Pipeline pipeline;
  check(pipeline.start(project,record(7,"Assets/import_7.wav",sim_make::AssetKind::Audio),
                       decoded({4},"fnv:wav")),"3 start");
  check(project.assets().remove(7),"3 remove");
  check(project.add_asset(record(7,"Assets/import_7.png")),"3 re-add");
  hybrid::AssetImportCompletion<Image> done;
  check(!settle(pipeline,done),"3 dropped");
  const auto* item=project.assets().find(7);
  check(item&&item->state==sim_make::AssetState::Pending&&item->content_hash.empty(),
        "3 new record untouched");
 }
 // 4. Same id and source but a state set meanwhile (another path finished it).
 {
  TestProject project;
  check(project.create(setup_for("State")),"4 create");
  Pipeline pipeline;
  check(pipeline.start(project,record(8,"Assets/import_8.png"),decoded({5},"fnv:8")),"4 start");
  check(project.assets().set_import_result(8,sim_make::AssetState::Failed,""),"4 set state");
  hybrid::AssetImportCompletion<Image> done;
  check(!settle(pipeline,done),"4 dropped");
  check(project.assets().find(8)->state==sim_make::AssetState::Failed,"4 state kept");
 }
 // 5. Record removed and not replaced: dropped, as before.
 {
  TestProject project;
  check(project.create(setup_for("Removed")),"5 create");
  Pipeline pipeline;
  check(pipeline.start(project,record(9,"Assets/import_9.png"),decoded({6},"")),"5 start");
  check(project.assets().remove(9),"5 remove");
  hybrid::AssetImportCompletion<Image> done;
  check(!settle(pipeline,done)&&!project.assets().find(9),"5 dropped");
 }
 // 6. Overlong hash: completes as Failed with no image instead of staying Pending.
 {
  TestProject project;
  check(project.create(setup_for("Long hash")),"6 create");
  Pipeline pipeline;
  check(pipeline.start(project,record(10,"Assets/import_10.png"),
                       decoded({7},std::string(129,'h'))),"6 start");
  hybrid::AssetImportCompletion<Image> done;
  check(settle(pipeline,done),"6 completes");
  const auto* item=project.assets().find(10);
  check(done.id==10&&done.state==sim_make::AssetState::Failed&&!done.image&&done.content_hash.empty(),
        "6 completion failed");
  check(item&&item->state==sim_make::AssetState::Failed&&item->content_hash.empty(),"6 catalog failed");
  // Exactly 128 characters is still accepted.
  check(pipeline.start(project,record(11,"Assets/import_11.png"),
                       decoded({8},std::string(128,'k'))),"6 start 128");
  check(settle(pipeline,done)&&done.state==sim_make::AssetState::Imported&&
        project.assets().find(11)->content_hash.size()==128,"6 128 accepted");
 }
 // 7. Project closed while decoding: dropped. A decode that throws still
 // marks the record Failed.
 {
  TestProject project;
  check(project.create(setup_for("Closed")),"7 create closed");
  Pipeline pipeline;
  check(pipeline.start(project,record(13,"Assets/import_13.png"),decoded({1},"")),"7 start closed");
  project.close();
  hybrid::AssetImportCompletion<Image> done;
  check(!settle(pipeline,done)&&!pipeline.busy(),"7 closed dropped");
  check(!pipeline.start(project,record(14,"Assets/import_14.png"),decoded({1},"")),"7 closed refuses start");
 }
 {
  TestProject project;
  check(project.create(setup_for("Throw")),"7 create");
  Pipeline pipeline;
  check(pipeline.start(project,record(12,"Assets/import_12.png"),
                       []()->hybrid::DecodedAsset<Image>{throw 1;}),"7 start");
  hybrid::AssetImportCompletion<Image> done;
  check(settle(pipeline,done)&&done.state==sim_make::AssetState::Failed&&
        project.assets().find(12)->state==sim_make::AssetState::Failed,"7 failed");
 }
 if(failures){std::fprintf(stderr,"%d check(s) failed\n",failures);return 1;}
 std::puts("hybrid_asset_import_guard_test passed");
 return 0;
}
