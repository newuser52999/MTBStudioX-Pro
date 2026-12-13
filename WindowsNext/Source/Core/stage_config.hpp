#pragma once
#include <array>
#include <string>
#include <iomanip>
#include <istream>
#include <ostream>
#include <cmath>
#include <limits>
#include <filesystem>
#include <utility>
#include "sim_make_asset_catalog.hpp"
namespace mtb::stage {
struct LayerConfig {std::wstring path;double depth=0,x=0,y=0;bool visible=true;};
struct StageConfig {std::array<LayerConfig,64> layers{};double camera_x=0,camera_y=0,zoom=1;};
inline bool valid_config(const StageConfig& c){
 if(!std::isfinite(c.camera_x)||!std::isfinite(c.camera_y)||!std::isfinite(c.zoom)||c.zoom<.1||c.zoom>8)return false;
 for(const auto& l:c.layers)if(l.path.size()>32767||l.path.find_first_of(L"\r\n")!=std::wstring::npos||!std::isfinite(l.depth)||l.depth<0||l.depth>1||!std::isfinite(l.x)||!std::isfinite(l.y))return false;
 return true;
}
inline bool valid_config_assets(const StageConfig& config,const std::filesystem::path& project_root,
 const sim_make::AssetCatalog& catalog,sim_make::EngineId engine){
 namespace fs=std::filesystem;
 if(!valid_config(config)||project_root.empty())return false;
 try{
  const auto root=fs::weakly_canonical(project_root);
  for(const auto& layer:config.layers){
   if(layer.path.empty())continue;
   const auto full=fs::weakly_canonical(fs::path(layer.path));
   const auto relative=full.lexically_relative(root);
   if(relative.empty()||relative.is_absolute()||!fs::is_regular_file(full))return false;
   const auto relative_text=relative.generic_string();
   bool found=false;
   for(const auto& asset:catalog.records()){
    if(asset.engine==engine&&asset.relative_source==relative_text&&
       asset.state==sim_make::AssetState::Imported&&
       (asset.kind==sim_make::AssetKind::Stage||asset.kind==sim_make::AssetKind::Background)){
     found=true;break;
    }
   }
   if(!found)return false;
  }
  return true;
 }catch(...){return false;}
}
// Project files keep layer paths relative to the project folder when the image
// lives inside it, so the folder can move between machines. Images outside the
// project folder keep their absolute path instead of being dropped.
inline bool make_project_relative(const StageConfig& editor,const std::filesystem::path& project_root,StageConfig& result){
 namespace fs=std::filesystem;
 if(!valid_config(editor)||project_root.empty()||!project_root.is_absolute())return false;
 try{
  const auto root=project_root.lexically_normal();
  auto next=editor;
  for(auto& layer:next.layers){
   if(layer.path.empty())continue;
   const fs::path path(layer.path);
   if(!path.is_absolute())continue;
   const auto relative=path.lexically_normal().lexically_relative(root);
   if(relative.empty()||relative.is_absolute()||*relative.begin()==fs::path(L".."))continue;
   layer.path=relative.generic_wstring();
  }
  if(!valid_config(next))return false;
  result=std::move(next);return true;
 }catch(...){return false;}
}
// Turns project-relative layer paths back into absolute paths under the project
// folder. A relative path that would leave the project folder is rejected.
inline bool resolve_project_paths(const StageConfig& stored,const std::filesystem::path& project_root,StageConfig& result){
 namespace fs=std::filesystem;
 if(!valid_config(stored)||project_root.empty()||!project_root.is_absolute())return false;
 try{
  const auto root=project_root.lexically_normal();
  auto next=stored;
  for(auto& layer:next.layers){
   if(layer.path.empty())continue;
   const fs::path path(layer.path);
   if(path.is_absolute()||path.has_root_name()||path.has_root_directory())continue;
   const auto full=(root/path).lexically_normal();
   const auto check=full.lexically_relative(root);
   if(check.empty()||check.is_absolute()||*check.begin()==fs::path(L".."))return false;
   layer.path=full.wstring();
  }
  if(!valid_config(next))return false;
  result=std::move(next);return true;
 }catch(...){return false;}
}
inline bool save_config(std::wostream& out,const StageConfig& c){
 if(!valid_config(c))return false;
 out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<L"MTB_STAGE_1\n"<<c.camera_x<<L' '<<c.camera_y<<L' '<<c.zoom<<L'\n';
 for(const auto& l:c.layers)out<<std::quoted(l.path)<<L' '<<l.depth<<L' '<<l.x<<L' '<<l.y<<L' '<<int(l.visible)<<L'\n';
 return bool(out);
}
inline bool load_config(std::wistream& in,StageConfig& c){
 std::wstring magic;StageConfig next;
 if(!(in>>magic>>next.camera_x>>next.camera_y>>next.zoom)||magic!=L"MTB_STAGE_1")return false;
 for(auto& l:next.layers){int visible;if(!(in>>std::quoted(l.path)>>l.depth>>l.x>>l.y>>visible)||(visible!=0&&visible!=1))return false;l.visible=visible!=0;}
 in>>std::ws;if(!in.eof()||!valid_config(next))return false;c=std::move(next);return true;
}
}
