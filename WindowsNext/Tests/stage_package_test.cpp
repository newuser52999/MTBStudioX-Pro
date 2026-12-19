#include "../Source/Core/stage_package.hpp"
#include <fstream>
#include <chrono>
int main(){namespace fs=std::filesystem;using namespace mtb::stage;
 auto root=fs::temp_directory_path()/("mtb_stage_test_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return 1;
 struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
 auto asset=root/"sky.png";{std::ofstream out(asset);out<<"asset";}
 StageConfig source,result;source.layers[0].path=asset.wstring();source.layers[1].path=asset.wstring();
 mtb::sim_make::AssetCatalog catalog;
 if(!catalog.add({501,mtb::sim_make::EngineId::Platformer,mtb::sim_make::AssetKind::Background,"Sky","sky.png","sha256:sky",mtb::sim_make::AssetState::Imported}))return 6;
 StageConfig catalog_result;
 if(!package_assets(source,root,root/"catalog_package",catalog,mtb::sim_make::EngineId::Platformer,catalog_result))return 7;
 if(!fs::exists(root/"catalog_package"/catalog_result.layers[0].path))return 8;
 auto pending=catalog;
 if(!pending.set_import_result(501,mtb::sim_make::AssetState::Pending,""))return 9;
 if(package_assets(source,root,root/"pending_package",pending,mtb::sim_make::EngineId::Platformer,catalog_result)||fs::exists(root/"pending_package"))return 10;
 if(package_assets(source,root,root/"wrong_engine_package",catalog,mtb::sim_make::EngineId::Fighting,catalog_result)||fs::exists(root/"wrong_engine_package"))return 11;
 if(!package_assets(source,root/"package",result))return 2;
 if(result.layers[0].path==result.layers[1].path||fs::path(result.layers[0].path).is_absolute()||!fs::exists(asset)||!fs::exists(root/"package"/result.layers[0].path))return 3;
 if(package_assets(source,root/"package",result))return 4;
 const auto committed_result_path=result.layers[0].path;
 source.layers[2].path=(root/"missing.png").wstring();
 if(package_assets(source,root/"failed",result)||fs::exists(root/"failed")||
    result.layers[0].path!=committed_result_path)return 5;
 // An image name outside the Windows codepage, and its catalog record in UTF-8.
 const auto japanese=root/L"\u7A7A.png";{std::ofstream out(japanese);out<<"asset";}
 StageConfig named;named.layers[0].path=japanese.wstring();
 if(!catalog.add({502,mtb::sim_make::EngineId::Platformer,mtb::sim_make::AssetKind::Background,"Sora","\xE7\xA9\xBA.png","sha256:sora",mtb::sim_make::AssetState::Imported}))return 12;
 if(!package_assets(named,root,root/"named",catalog,mtb::sim_make::EngineId::Platformer,result)||
    fs::path(result.layers[0].path).filename()!=fs::path(L"0_\u7A7A.png")||!fs::exists(root/"named"/result.layers[0].path))return 13;
 return 0;}
