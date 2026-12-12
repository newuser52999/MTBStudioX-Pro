#include "../Source/Core/stage_package.hpp"
#include <fstream>
#include <chrono>
int main(){namespace fs=std::filesystem;using namespace mtb::stage;
 auto root=fs::temp_directory_path()/("mtb_stage_test_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return 1;
 struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
 auto asset=root/"sky.png";{std::ofstream out(asset);out<<"asset";}
 StageConfig source,result;source.layers[0].path=asset.wstring();source.layers[1].path=asset.wstring();
 if(!package_assets(source,root/"package",result))return 2;
 if(result.layers[0].path==result.layers[1].path||fs::path(result.layers[0].path).is_absolute()||!fs::exists(asset)||!fs::exists(root/"package"/result.layers[0].path))return 3;
 if(package_assets(source,root/"package",result))return 4;
 source.layers[2].path=(root/"missing.png").wstring();
 if(package_assets(source,root/"failed",result)||fs::exists(root/"failed")||result.layers[0].path.empty())return 5;
 return 0;}
