#pragma once
#include "stage_background.hpp"
#include "stage_config.hpp"
#include "sim_make_asset_catalog.hpp"
#include <cstdint>
#include <filesystem>
#include <vector>

namespace mtb::stage {
struct StageTextureBinding {
 std::uint64_t asset_id=0;
 std::uint64_t texture_id=0;
 std::uint32_t width=0,height=0;
};
class StageEditorRuntimeBridge {
 StageConfig config_{};
 Background background_{};
 bool ready_=false;
public:
 bool ready()const{return ready_;}
 // Layer paths are absolute: relative ones were resolved under project_root.
 const StageConfig& config()const{return config_;}
 const Background& background()const{return background_;}
 bool load(const StageConfig& config,const std::filesystem::path& project_root,
           const sim_make::AssetCatalog& catalog,sim_make::EngineId engine,
           const std::vector<StageTextureBinding>& textures){
  // The session keeps layer paths relative to the project folder once the
  // project has been saved (store_editor_stage), so resolve them against
  // project_root here. Before, a relative path was resolved against the
  // process's working folder, so a saved project's stage never loaded.
  namespace fs=std::filesystem;
  if(project_root.empty())return false;
  StageConfig resolved;
  try{
   if(!resolve_project_paths(config,fs::absolute(project_root),resolved))return false;
  }catch(...){return false;}
  if(!valid_config_assets(resolved,project_root,catalog,engine))return false;
  Background next;
  try{
   const auto root=fs::weakly_canonical(project_root);
   for(std::size_t i=0;i<resolved.layers.size();++i){
    const auto& layer=resolved.layers[i];if(layer.path.empty()||!layer.visible)continue;
    const auto full=fs::weakly_canonical(fs::path(layer.path));
    const auto relative=mtb::path_generic_utf8(full.lexically_relative(root));
    const sim_make::AssetRecord* record=nullptr;
    for(const auto& item:catalog.records()){
     if(item.engine==engine&&item.relative_source==relative&&
        (item.kind==sim_make::AssetKind::Background||item.kind==sim_make::AssetKind::Stage)&&
        item.state==sim_make::AssetState::Imported){
      record=&item;break;
     }
    }
    if(!record)return false;
    const StageTextureBinding* texture=nullptr;
    for(const auto& candidate:textures)if(candidate.asset_id==record->id){texture=&candidate;break;}
    if(!texture||!texture->texture_id||!texture->width||!texture->height)return false;
    if(!next.add({{static_cast<std::uint64_t>(i+1),layer.depth,layer.x,layer.y,true},
                  texture->texture_id,texture->width,texture->height}))return false;
   }
  }catch(...){return false;}
  config_=std::move(resolved);background_=std::move(next);ready_=true;return true;
 }
 std::vector<mtb::sprites::RenderSprite> render_commands(mtb::parallax::Position camera,double zoom,mtb::parallax::Position pivot={})const{
  if(!ready_)return {};
  return background_.commands(camera,zoom,pivot);
 }
 void clear(){config_=StageConfig{};background_=Background{};ready_=false;}
};
} // namespace mtb::stage
