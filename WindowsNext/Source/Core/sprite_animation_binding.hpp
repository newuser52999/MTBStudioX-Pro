#pragma once
#include "sprite_animation_controller.hpp"
#include "sprite_scene.hpp"
namespace mtb::sprites {
struct AnimationSet { const Atlas* idle=nullptr; const Atlas* walk=nullptr; const Atlas* run=nullptr; const Atlas* attack=nullptr; };
inline const Atlas* atlas_for_state(const AnimationSet& set,AnimationState state){switch(state){case AnimationState::idle:return set.idle;case AnimationState::walk:return set.walk;case AnimationState::run:return set.run;case AnimationState::attack:return set.attack;}return nullptr;}
inline bool bind_animation_state(SpriteBinding& binding,const AnimationSet& set,AnimationController& controller,unsigned facing,Playback& playback){
 const Atlas* selected=atlas_for_state(set,controller.state());
 if(!selected||!selected->valid()||facing>=selected->facings)return false;
 if(binding.atlas!=selected||binding.facing!=facing){binding.atlas=selected;binding.facing=facing;playback.stop();playback.play();}
 return true;
}
inline bool update_character_animation(SpriteBinding& binding,const AnimationSet& set,AnimationController& controller,Playback& playback,bool moving,bool running,unsigned facing,double delta){
 controller.set_locomotion(moving,running);
 if(!bind_animation_state(binding,set,controller,facing,playback))return false;
 return advance_binding(binding,playback,delta);
}
}
