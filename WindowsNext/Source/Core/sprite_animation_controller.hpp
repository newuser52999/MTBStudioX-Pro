#pragma once
#include <cstdint>
namespace mtb::sprites {
enum class AnimationState : std::uint8_t { idle, walk, run, attack };
class AnimationController {
 AnimationState state_=AnimationState::idle;
 bool attack_active_=false;
public:
 AnimationState state()const{return state_;}
 bool attack_active()const{return attack_active_;}
 void set_locomotion(bool moving,bool running){if(attack_active_)return;state_=!moving?AnimationState::idle:(running?AnimationState::run:AnimationState::walk);}
 void begin_attack(){attack_active_=true;state_=AnimationState::attack;}
 void finish_attack(bool moving,bool running){attack_active_=false;set_locomotion(moving,running);}
 void reset(){attack_active_=false;state_=AnimationState::idle;}
};
}
