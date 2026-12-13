#include "../Source/AppShell/autosave.hpp"
#include "../Source/Core/hybrid_project_files.hpp"
#include "../Source/Core/stage_editor_document.hpp"
#include <cassert>
#include <filesystem>
int main(){
 namespace fs=std::filesystem;
 using mtb::stage::StageConfig;
 const auto base=fs::temp_directory_path()/"mtb_stage_editor_document_test";
 fs::remove_all(base);
 const auto folder=base/"project",outside=base/"shared";
 fs::create_directories(folder);fs::create_directories(outside);
 const auto file=folder/"Game.mtbx";

 StageConfig editor;
 assert(!mtb::stage::has_layers(editor));
 assert(mtb::stage::free_layer_slot(editor)==0);
 editor.layers[0]={(folder/"art"/"sky.png").wstring(),0.25,-12,8,true};
 editor.layers[5]={(outside/"clouds.png").wstring(),0.75,40,-3,false};
 assert(mtb::stage::has_layers(editor));
 assert(mtb::stage::free_layer_slot(editor)==1);

 mtb::sim_make::ProjectSetup setup;
 setup.project_name="Reopen";setup.engine=mtb::sim_make::EngineId::Platformer;
 mtb::sim_make::HybridProjectSession session;
 assert(!mtb::stage::store_editor_stage(editor,0,0,1,file,session)); // closed project
 assert(session.create(setup));
 assert(!mtb::stage::store_editor_stage(editor,0,0,9,file,session)); // zoom out of range
 assert(!mtb::stage::store_editor_stage(editor,0,0,1,"relative.mtbx",session)); // no folder
 assert(mtb::stage::store_editor_stage(editor,96,-64,1.5625,file,session));
 assert(fs::path(session.stage_config().layers[0].path)==fs::path("art/sky.png"));
 assert(mtb::sim_make::save_project_file(file,session,3));

 auto check=[&](const StageConfig& loaded,const fs::path& root,double x){
  assert(fs::path(loaded.layers[0].path)==(root/"art"/"sky.png"));
  assert(fs::path(loaded.layers[5].path)==(outside/"clouds.png"));
  assert(loaded.layers[0].depth==0.25&&loaded.layers[0].x==-12&&loaded.layers[0].y==8&&loaded.layers[0].visible);
  assert(loaded.layers[5].depth==0.75&&loaded.layers[5].x==40&&loaded.layers[5].y==-3&&!loaded.layers[5].visible);
  assert(loaded.camera_x==x&&loaded.camera_y==-64&&loaded.zoom==1.5625);
  assert(loaded.layers[1].path.empty());
 };

 // Reopen in a fresh session.
 mtb::sim_make::HybridProjectSession reopened;
 assert(mtb::sim_make::load_project_file(file,reopened));
 StageConfig restored;
 assert(mtb::stage::read_project_stage(reopened,file,restored));
 check(restored,folder,96);

 // An autosave holds the newer camera; recovery resolves against the same folder.
 assert(mtb::stage::store_editor_stage(restored,128,-64,1.5625,file,reopened));
 assert(mtb::sim_make::save_project_file(mtb::app::autosave_path(file),reopened,2));
 mtb::sim_make::HybridProjectSession recovered;
 assert(!mtb::app::recover_autosave(file,[&](const fs::path& path){
  return mtb::sim_make::load_project_file(path,recovered);
 }).empty());
 StageConfig after_recovery;
 assert(mtb::stage::read_project_stage(recovered,file,after_recovery));
 check(after_recovery,folder,128);

 // The whole project folder can move; images inside it move with it.
 const auto moved=base/"moved";
 fs::rename(folder,moved);
 mtb::sim_make::HybridProjectSession elsewhere;
 assert(mtb::sim_make::load_project_file(moved/"Game.mtbx",elsewhere));
 StageConfig after_move;
 assert(mtb::stage::read_project_stage(elsewhere,moved/"Game.mtbx",after_move));
 check(after_move,moved,96);

 // A stored path that leaves the folder is kept as stored, not silently dropped.
 auto escaping=elsewhere.stage_config();
 escaping.layers[2]={L"../secret.png",0.5,0,0,true};
 assert(elsewhere.update_stage_config(escaping));
 StageConfig kept;
 assert(!mtb::stage::read_project_stage(elsewhere,moved/"Game.mtbx",kept));
 assert(kept.layers[2].path==L"../secret.png"&&kept.layers[0].path==escaping.layers[0].path);

 fs::remove_all(base);
}
