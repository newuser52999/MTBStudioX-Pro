#include "../Source/Core/stage_config.hpp"
#include "../Source/Core/hybrid_project_session.hpp"
#include <sstream>
#include <fstream>
#include <chrono>
int main(){
 using namespace mtb::stage;namespace fs=std::filesystem;
 StageConfig a,b;a.layers[63]={L"C:\\Stage Assets\\sky.png",.75,-32,64,false};a.camera_x=123.5;a.zoom=2;
 std::wstringstream s;if(!save_config(s,a)||!load_config(s,b)||b.layers[63].path!=a.layers[63].path||b.layers[63].depth!=.75||b.layers[63].x!=-32||b.layers[63].visible||b.camera_x!=123.5||b.zoom!=2)return 1;
 std::wistringstream bad(L"MTB_STAGE_1 0 0 1");if(load_config(bad,b)||b.zoom!=2)return 2;a.zoom=0;if(valid_config(a))return 3;
 auto root=fs::temp_directory_path()/("mtb_stage_config_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return 4;
 struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
 auto sky=root/"sky.png";{std::ofstream out(sky);out<<"sky";}
 StageConfig stage;stage.layers[0].path=sky.wstring();
 mtb::sim_make::AssetCatalog catalog;
 if(!catalog.add({601,mtb::sim_make::EngineId::Platformer,mtb::sim_make::AssetKind::Background,"Sky","sky.png","sha256:sky",mtb::sim_make::AssetState::Imported}))return 5;
 if(!valid_config_assets(stage,root,catalog,mtb::sim_make::EngineId::Platformer))return 6;
 mtb::sim_make::HybridProjectSession project;
 mtb::sim_make::ProjectSetup setup;setup.project_name="Stage integration";setup.engine=mtb::sim_make::EngineId::Platformer;
 if(!project.create(setup)||!project.add_asset({602,mtb::sim_make::EngineId::Platformer,mtb::sim_make::AssetKind::Background,"Sky","sky.png","sha256:sky",mtb::sim_make::AssetState::Imported}))return 11;
 if(!project.set_stage_config(stage,root)||project.stage_config().layers[0].path!=stage.layers[0].path)return 12;
 StageConfig rejected=stage;rejected.layers[0].path=(root.parent_path()/"missing.png").wstring();
 if(project.set_stage_config(rejected,root)||project.stage_config().layers[0].path!=stage.layers[0].path)return 13;
 if(valid_config_assets(stage,root,catalog,mtb::sim_make::EngineId::Fighting))return 7;
 auto pending=catalog;if(!pending.set_import_result(601,mtb::sim_make::AssetState::Pending,""))return 8;
 if(valid_config_assets(stage,root,pending,mtb::sim_make::EngineId::Platformer))return 9;
 stage.layers[0].path=(root.parent_path()/"outside_stage_asset.png").wstring();
 if(valid_config_assets(stage,root,catalog,mtb::sim_make::EngineId::Platformer))return 10;
 // Project-relative layer paths: images inside the project folder become
 // relative, images outside stay absolute, and resolving restores the full path.
 StageConfig editor;editor.camera_x=9;
 editor.layers[0].path=(root/"Stages"/"sky.png").wstring();
 editor.layers[1].path=(root.parent_path()/"shared_sky.png").wstring();
 editor.layers[2].path=L"Stages/already.png";
 editor.layers[3].path=(root/"Stages"/".."/".."/"escaped.png").wstring();
 StageConfig portable;
 if(!make_project_relative(editor,root,portable)||portable.layers[0].path!=L"Stages/sky.png"||
    portable.layers[1].path!=editor.layers[1].path||portable.layers[2].path!=L"Stages/already.png"||
    portable.layers[3].path!=editor.layers[3].path||portable.camera_x!=9)return 14;
 StageConfig resolved;
 if(!resolve_project_paths(portable,root,resolved)||
    fs::path(resolved.layers[0].path)!=(root/"Stages"/"sky.png").lexically_normal()||
    fs::path(resolved.layers[2].path)!=(root/"Stages"/"already.png").lexically_normal()||
    resolved.layers[1].path!=editor.layers[1].path||resolved.camera_x!=9)return 15;
 StageConfig escaping;escaping.layers[0].path=L"Stages/../../outside.png";
 StageConfig untouched=resolved;
 if(resolve_project_paths(escaping,root,untouched)||untouched.layers[0].path!=resolved.layers[0].path)return 16;
 if(make_project_relative(editor,fs::path("relative_root"),portable)||resolve_project_paths(portable,fs::path(),resolved))return 17;
 StageConfig invalid=editor;invalid.zoom=0;
 if(make_project_relative(invalid,root,portable)||resolve_project_paths(invalid,root,resolved))return 18;

 // A project-relative symlink must not be allowed to resolve outside the
 // project root. Some Windows environments do not grant symlink privileges;
 // run this security regression whenever the filesystem permits creation.
 const auto outside_target=root.parent_path()/"mtb_stage_outside_target.txt";
 const auto outside_link=root/"linked_outside.txt";
 {std::ofstream out(outside_target);out<<"outside";}
 std::error_code symlink_error;
 fs::create_symlink(outside_target,outside_link,symlink_error);
 if(!symlink_error){
  StageConfig linked;linked.layers[0].path=L"linked_outside.txt";
  StageConfig preserved=resolved;
  if(resolve_project_paths(linked,root,preserved)||
     preserved.layers[0].path!=resolved.layers[0].path)return 19;

  StageConfig absolute_link;absolute_link.layers[0].path=outside_link.wstring();
  StageConfig portable_link;
  if(!make_project_relative(absolute_link,root,portable_link)||
     portable_link.layers[0].path!=absolute_link.layers[0].path)return 20;
 }
 {std::error_code ec;fs::remove(outside_target,ec);}
 // A project opened through a linked folder (like a short name or a mapped
 // drive) keeps that folder in its paths, and the escape check still works.
 const auto alias=root.parent_path()/(root.filename().string()+"_alias");
 std::error_code alias_error;fs::create_directory_symlink(root,alias,alias_error);
 if(!alias_error){
  StageConfig opened;opened.layers[0].path=(alias/"sky.png").wstring();opened.layers[1].path=(root/"sky.png").wstring();
  StageConfig stored,reopened;
  const bool same=make_project_relative(opened,alias,stored)&&stored.layers[0].path==L"sky.png"&&stored.layers[1].path==L"sky.png"&&
   resolve_project_paths(stored,alias,reopened)&&fs::path(reopened.layers[0].path)==alias/"sky.png";
  StageConfig linked;linked.layers[0].path=L"linked_outside.txt";
  {std::ofstream out(outside_target);out<<"outside";}
  const bool escaped=!symlink_error&&resolve_project_paths(linked,alias,reopened);
  std::error_code ec;fs::remove(outside_target,ec);fs::remove(alias,ec);
  if(!same)return 21;
  if(escaped)return 22;
 }
 return 0;
}
