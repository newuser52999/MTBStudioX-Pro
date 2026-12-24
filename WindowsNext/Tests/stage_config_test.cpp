#include "../Source/Core/stage_config.hpp"
#include "../Source/Core/hybrid_project_session.hpp"
#include <sstream>
#include <fstream>
#include <chrono>
#ifdef _WIN32
#include "../Source/AppShell/utf8_config_file.hpp"
#include "../Source/Core/fighting_roster_config.hpp"
#include <iterator>

static int test_utf8_files(const std::filesystem::path& root){
 namespace io=mtb::shell::utf8_config;
 using namespace mtb;
 const auto file=root/L"\u821E\u53F0.mtbStage";
 const std::wstring path=L"Assets\\Caf\u00E9 \u96EA \U0001F680.png";
 stage::StageConfig source,restored;
 source.layers[63].path=path;
 source.camera_x=1.25;
 if(!io::save(file,source,stage::save_config))return 14;
 std::string bytes;
 {
  std::ifstream in(file,std::ios::binary);
  bytes.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
 }
 if(bytes.find("MTB_STAGE_1\r\n1.25 ")!=0||
    bytes.find("Caf\xC3\xA9 \xE9\x9B\xAA \xF0\x9F\x9A\x80.png")==std::string::npos)return 15;
 if(!io::load(file,restored,stage::load_config)||restored.layers[63].path!=path||restored.camera_x!=1.25)return 16;
 // Reject an unpaired UTF-16 surrogate before touching the existing file.
 source.layers[63].path.assign(1,static_cast<wchar_t>(0xD800));
 if(io::save(file,source,stage::save_config)||!io::load(file,restored,stage::load_config))return 17;
 const auto backup=root/L"stage.bak";
 {std::ofstream out(backup,std::ios::binary);out<<"\xEF\xBB\xBF"<<bytes;}
 if(!io::load(backup,restored,stage::load_config)||restored.layers[63].path!=path)return 18;
 // A truncated multibyte suffix must not be silently treated as EOF.
 {std::ofstream out(file,std::ios::binary|std::ios::app);out<<"\xE2\x82";}
 restored.camera_x=9;
 if(io::load(file,restored,stage::load_config)||restored.camera_x!=9)return 19;
 fighting::RosterConfig roster{},loaded{};
 roster[1][5].path=path;
 const auto cfg=root/L"fighter_roster.cfg";
 if(!io::save(cfg,roster,fighting::save_roster)||!io::load(cfg,loaded,fighting::load_roster)||
    loaded[1][5].path!=path)return 20;
 return 0;
}
#endif
int main(){
 using namespace mtb::stage;namespace fs=std::filesystem;
 StageConfig a,b;a.layers[63]={L"C:\\Stage Assets\\sky.png",.75,-32,64,false};a.camera_x=123.5;a.zoom=2;
 std::wstringstream s;if(!save_config(s,a)||!load_config(s,b)||b.layers[63].path!=a.layers[63].path||b.layers[63].depth!=.75||b.layers[63].x!=-32||b.layers[63].visible||b.camera_x!=123.5||b.zoom!=2)return 1;
 std::wistringstream bad(L"MTB_STAGE_1 0 0 1");if(load_config(bad,b)||b.zoom!=2)return 2;a.zoom=0;if(valid_config(a))return 3;
 auto root=fs::temp_directory_path()/("mtb_stage_config_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return 4;
 struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
#ifdef _WIN32
 if(const int result=test_utf8_files(root))return result;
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
