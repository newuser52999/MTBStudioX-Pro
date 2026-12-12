#pragma once
#include "sprite_scene.hpp"
namespace mtb::sprites {
struct TextureBinding { std::uint64_t object_id,texture_id; std::uint32_t width,height; };
struct RenderSprite { DrawSprite sprite; std::uint64_t texture_id; double u0,v0,u1,v1; };
inline std::vector<RenderSprite> render_commands(const std::vector<DrawSprite>& sprites,const std::vector<TextureBinding>& textures){
 std::vector<RenderSprite> out;
 for(const auto& s:sprites)for(const auto& t:textures){
  if(t.object_id!=s.id)continue;
  const auto& f=s.frame;
  if(t.texture_id&&t.width&&t.height&&f.width&&f.height&&f.x<t.width&&f.y<t.height&&f.width<=t.width-f.x&&f.height<=t.height-f.y)
   out.push_back({s,t.texture_id,double(f.x)/t.width,double(f.y)/t.height,double(f.x+f.width)/t.width,double(f.y+f.height)/t.height});
  break;
 }
 return out;
}
}
