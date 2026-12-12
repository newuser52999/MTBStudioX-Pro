#pragma once
#include "scene2d.hpp"
#include "sprite_atlas.hpp"
namespace mtb::sprites {
struct DrawSprite { std::uint64_t id; mtb::scene2d::Bounds bounds; Frame frame; };
inline std::vector<DrawSprite> build_draw_list(const mtb::scene2d::Scene& scene,const Atlas& atlas,unsigned facing,std::uint64_t time_ms){
 std::vector<DrawSprite> out;
 const auto index=atlas.frame_for(facing,time_ms);
 if(index>=atlas.frames.size())return out;
 for(auto id:scene.draw_order()){
  const auto* object=scene.find(id);
  if(object)out.push_back({id,object->bounds,atlas.frames[index]});
 }
 return out;
}

// Independent per-object animation bindings. Atlas ownership stays with caller.
struct SpriteBinding { std::uint64_t id; const Atlas* atlas; unsigned facing; std::uint64_t time_ms; };
inline std::vector<DrawSprite> build_draw_list(const mtb::scene2d::Scene& scene,const std::vector<SpriteBinding>& bindings){
 std::vector<DrawSprite> out;
 for(auto id:scene.draw_order()){
  for(const auto& binding:bindings){
   if(binding.id!=id)continue;
   if(binding.atlas){
    const auto index=binding.atlas->frame_for(binding.facing,binding.time_ms);
    if(index<binding.atlas->frames.size())out.push_back({id,scene.find(id)->bounds,binding.atlas->frames[index]});
   }
   break;
  }
 }
 return out;
}
}
