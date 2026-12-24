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
 const StageConfig& config()const{return config_;}
 const Background& background()const{return background_;}
 bool load(const StageConfig& config,const std::filesystem::path& project_root,
           const sim_make::AssetCatalog& catalog,sim_make::EngineId engine,
           const std::vector<StageTextureBinding>& textures){
  if(!valid_config_assets(config,project_root,catalog,engine))return false;
  Background next;
  namespace fs=std::filesystem;
  try{
   const auto root=fs::weakly_canonical(project_root);
   for(std::size_t i=0;i<config.layers.size();++i){
    const auto& layer=config.layers[i];if(layer.path.empty()||!layer.visible)continue;
    const auto full=fs::weakly_canonical(fs::path(layer.path));
    const auto relative=mtb::path_generic_utf8(full.lexically_relative(root));
    const sim_make::AssetRecord* record=nullptr;
    for(const auto& item:catalog.records()){
     if(item.engine==engine&&item.relative_source==relative&&
        item.kind==sim_make::AssetKind::Background&&item.state==sim_make::AssetState::Imported){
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
  config_=config;background_=std::move(next);ready_=true;return true;
 }
 std::vector<mtb::sprites::RenderSprite> render_commands(mtb::parallax::Position camera,double zoom,mtb::parallax::Position pivot={})const{
  if(!ready_)return {};
  return background_.commands(camera,zoom,pivot);
 }
 void clear(){config_=StageConfig{};background_=Background{};ready_=false;}
};
} // namespace mtb::stage
