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
 namespace fs=std::filesystem;
 if(!valid_config(source)||project_root.empty()||directory.empty())return false;
 try{
  const auto root=fs::weakly_canonical(project_root);
  for(const auto& layer:source.layers){
   if(layer.path.empty())continue;
   const auto full=fs::weakly_canonical(fs::path(layer.path));
   const auto relative=full.lexically_relative(root);
   if(relative.empty()||relative.is_absolute())return false;
   const auto relative_text=relative.generic_string();
   const sim_make::AssetRecord* matched=nullptr;
   for(const auto& item:catalog.records()){
    if(item.engine==engine&&item.relative_source==relative_text){matched=&item;break;}
   }
   if(!matched||matched->state!=sim_make::AssetState::Imported||
      (matched->kind!=sim_make::AssetKind::Stage&&matched->kind!=sim_make::AssetKind::Background)||
      !fs::is_regular_file(full))return false;
  }
  return package_assets(source,directory,result);
 }catch(...){return false;}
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
