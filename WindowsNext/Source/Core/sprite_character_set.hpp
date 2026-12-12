#pragma once
#include "sprite_animation_binding.hpp"
#include <vector>
#include "sprite_render_commands.hpp"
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
}
