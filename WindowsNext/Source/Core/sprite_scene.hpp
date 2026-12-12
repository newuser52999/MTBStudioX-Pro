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
}
