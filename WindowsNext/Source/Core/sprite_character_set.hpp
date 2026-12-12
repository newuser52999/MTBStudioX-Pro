#pragma once
#include "sprite_animation_binding.hpp"
#include "sim_make_asset_catalog.hpp"
#include <vector>
#include "sprite_vertex_batch.hpp"
namespace mtb::sprites {
struct CharacterAnimation {
 SpriteBinding binding;
 AnimationSet animations;
 AnimationController controller;
 Playback playback;
 bool moving=false,running=false;
 unsigned facing=0;
 bool attack_completed=false;
};
enum class CharacterAnimationSlot : std::uint8_t { Idle, Walk, Run, Attack };
inline bool bind_imported_character_animation(const sim_make::AssetCatalog& catalog,
 sim_make::EngineId engine,std::uint64_t asset_id,CharacterAnimationSlot slot,
 const Atlas& atlas,AnimationSet& output){
 const auto* asset=catalog.find(asset_id);
 if(!asset||asset->engine!=engine||asset->kind!=sim_make::AssetKind::Animation||
    asset->state!=sim_make::AssetState::Imported||!atlas.valid())return false;
 switch(slot){
  case CharacterAnimationSlot::Idle:output.idle=&atlas;break;
  case CharacterAnimationSlot::Walk:output.walk=&atlas;break;
  case CharacterAnimationSlot::Run:output.run=&atlas;break;
  case CharacterAnimationSlot::Attack:output.attack=&atlas;break;
  default:return false;
 }
 return true;
}
inline bool bind_imported_character_texture(const sim_make::AssetCatalog& catalog,
 sim_make::EngineId engine,std::uint64_t asset_id,std::uint64_t scene_object_id,
 std::uint64_t texture_id,std::uint32_t width,std::uint32_t height,TextureBinding& output){
 const auto* asset=catalog.find(asset_id);
 if(!asset||asset->engine!=engine||asset->kind!=sim_make::AssetKind::Character||
    asset->state!=sim_make::AssetState::Imported||!scene_object_id||!texture_id||!width||!height)return false;
 output={scene_object_id,texture_id,width,height};
 return true;
}
inline bool unique_character_ids(const std::vector<CharacterAnimation>& characters);
inline bool update_characters(std::vector<CharacterAnimation>& characters,double delta){
 if(!std::isfinite(delta)||delta<0||!unique_character_ids(characters))return false;
 auto next=characters;
 for(auto& character:next){
  if(!tick_attack_completion(character.binding,character.animations,character.controller,character.playback,character.moving,character.running,character.facing,delta,character.attack_completed))return false;
 }
 characters.swap(next);
 return true;
}
inline bool unique_character_ids(const std::vector<CharacterAnimation>& characters){
 for(std::size_t i=0;i<characters.size();++i)for(std::size_t j=i+1;j<characters.size();++j)if(characters[i].binding.id==characters[j].binding.id)return false;
 return true;
}
inline std::vector<RenderSprite> character_render_commands(const mtb::scene2d::Scene& scene,const std::vector<CharacterAnimation>& characters,const std::vector<TextureBinding>& textures){
 if(!unique_character_ids(characters))return {};
 std::vector<SpriteBinding> bindings;bindings.reserve(characters.size());
 for(const auto& c:characters)bindings.push_back(c.binding);
 return render_commands(build_draw_list(scene,bindings),textures);
}
inline bool prepare_character_batch(const mtb::scene2d::Scene& scene,const std::vector<CharacterAnimation>& characters,const std::vector<TextureBinding>& textures,double width,double height,VertexBatch& batch,std::size_t max_vertices=600000){
 if(!unique_character_ids(characters)||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return false;
 return prepare_batch(build_quads(character_render_commands(scene,characters,textures),width,height),batch,max_vertices);
}
}
