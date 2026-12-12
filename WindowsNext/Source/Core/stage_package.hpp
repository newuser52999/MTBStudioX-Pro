#pragma once
#include "stage_config.hpp"
#include "sim_make_asset_catalog.hpp"
#include <filesystem>
namespace mtb::stage {
// Copies referenced assets into a new package directory; never overwrites originals.
inline bool package_assets(const StageConfig& source,const std::filesystem::path& directory,StageConfig& result);
inline bool package_assets(const StageConfig& source,const std::filesystem::path& project_root,
 const std::filesystem::path& directory,const sim_make::AssetCatalog& catalog,
 sim_make::EngineId engine,StageConfig& result){
 if(directory.empty()||!valid_config_assets(source,project_root,catalog,engine))return false;
 return package_assets(source,directory,result);
}
inline bool package_assets(const StageConfig& source,const std::filesystem::path& directory,StageConfig& result){
 if(!valid_config(source)||directory.empty())return false;
 namespace fs=std::filesystem;
 try{
 if(!fs::create_directory(directory))return false;
 try{
 fs::create_directory(directory/L"Assets");
 auto next=source;
 for(unsigned i=0;i<next.layers.size();++i){
 auto& layer=next.layers[i];if(layer.path.empty())continue;
 fs::path original(layer.path);
 if(!original.is_absolute()||!fs::is_regular_file(original))throw fs::filesystem_error("invalid asset",original,std::make_error_code(std::errc::invalid_argument));
 auto relative=fs::path(L"Assets")/(std::to_wstring(i)+L"_"+original.filename().wstring());
 if(!fs::copy_file(original,directory/relative))throw fs::filesystem_error("copy failed",original,std::make_error_code(std::errc::io_error));
 layer.path=relative.wstring();
 }
 result=std::move(next);return true;
 }catch(...){std::error_code ec;fs::remove_all(directory,ec);return false;}
 }catch(...){return false;}
}
}
