#ifdef _WIN32
#include "../Source/Core/config_utf8.hpp"
#include "../Source/Core/fighting_roster_config.hpp"
#endif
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
#ifdef _WIN32
 const auto config_file=root/L"stage-\u03a9.cfg";
 StageConfig original,roundtrip;
 original.layers[0].path=L"\u8def\u5f84\\\U0001F3AE.png";
 if(!mtb::config_utf8::write(config_file,save_config,original)||
    !mtb::config_utf8::read(config_file,load_config,roundtrip)||
    roundtrip.layers[0].path!=original.layers[0].path)return 101;
 StageConfig invalid=original;
 invalid.layers[0].path.assign(1,static_cast<wchar_t>(0xd800));
 if(mtb::config_utf8::write(config_file,save_config,invalid)||
    !mtb::config_utf8::read(config_file,load_config,roundtrip)||
    roundtrip.layers[0].path!=original.layers[0].path)return 102;
 mtb::fighting::RosterConfig roster{},restored{};
 roster[0][0].path=original.layers[0].path;
 if(!mtb::config_utf8::write(config_file,mtb::fighting::save_roster,roster)||
    !mtb::config_utf8::read(config_file,mtb::fighting::load_roster,restored)||
    restored[0][0].path!=roster[0][0].path)return 103;
 {std::ofstream bad_bytes(config_file,std::ios::binary);bad_bytes<<"\xc0\xaf";}
 if(mtb::config_utf8::read(config_file,load_config,roundtrip)||
    roundtrip.layers[0].path!=original.layers[0].path)return 104;
#endif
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
 return 0;
}
