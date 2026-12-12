#pragma once
#include "sprite_animation_controller.hpp"
#include "sprite_scene.hpp"
namespace mtb::sprites {
struct AnimationSet { const Atlas* idle=nullptr; const Atlas* walk=nullptr; const Atlas* run=nullptr; const Atlas* attack=nullptr; };
inline const Atlas* atlas_for_state(const AnimationSet& set,AnimationState state){switch(state){case AnimationState::idle:return set.idle;case AnimationState::walk:return set.walk;case AnimationState::run:return set.run;case AnimationState::attack:return set.attack;}return nullptr;}
inline bool bind_animation_state(SpriteBinding& binding,const AnimationSet& set,AnimationController& controller,unsigned facing,Playback& playback){
 const Atlas* selected=atlas_for_state(set,controller.state());
 if(!selected||selected->frame_for(facing,0)>=selected->frames.size())return false;
 if(binding.atlas!=selected||binding.facing!=facing){binding.atlas=selected;binding.facing=facing;playback.stop();playback.play();}
 return true;
}
inline bool update_character_animation(SpriteBinding& binding,const AnimationSet& set,AnimationController& controller,Playback& playback,bool moving,bool running,unsigned facing,double delta){
 controller.set_locomotion(moving,running);
 if(!bind_animation_state(binding,set,controller,facing,playback))return false;
 return advance_binding(binding,playback,delta);
}
inline bool tick_attack_completion(SpriteBinding& binding,const AnimationSet& set,AnimationController& controller,Playback& playback,bool moving,bool running,unsigned facing,double delta,bool& completed){
 completed=false;
 if(!std::isfinite(delta)||delta<0)return false;
 auto b=binding;auto c=controller;auto p=playback;
 if(c.attack_active()){
  if(p.looping()){p.stop();p.play();}
  p.set_loop(false);
 }
 if(!update_character_animation(b,set,c,p,moving,running,facing,delta))return false;
 if(c.attack_active()&&!p.playing()){
  std::uint64_t duration=0;for(const auto& f:b.atlas->frames)if(f.facing==b.facing)duration+=f.duration_ms;
  if(p.time_ms()>=duration){c.finish_attack(moving,running);p.stop();p.set_loop(true);if(!bind_animation_state(b,set,c,facing,p))return false;p.play();if(!advance_binding(b,p,0))return false;completed=true;}
 }
 binding=b;controller=c;playback=p;return true;
}
}
