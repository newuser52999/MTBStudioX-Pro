#pragma once
#include "fighting_gamepad_dispatch.hpp"
#include "sprite_animation_controller.hpp"
namespace mtb::fighting {
// damage: what one hit of this move deals; 0 = the amount the caller passes.
struct Move {std::uint64_t id=0;unsigned duration=0;unsigned active_begin=0,active_end=0;unsigned damage=0;
 // Optional damage against a blocking target only. Existing moves retain chip damage.
 unsigned guard_break_damage=0;
};
class MoveExecution {
 std::vector<Move> moves_;
 Move current_{};
 unsigned age_=0;
public:
 bool add(Move m){if(!m.id||!m.duration||m.active_begin>=m.active_end||m.active_end>m.duration)return false;for(auto v:moves_)if(v.id==m.id)return false;moves_.push_back(m);return true;}
 bool start(std::uint64_t id,mtb::sprites::AnimationController& animation){
 if(current_.id)return false;
 for(auto m:moves_)if(m.id==id){current_=m;age_=0;animation.begin_attack();return true;}
 return false;
 }
 void cancel(mtb::sprites::AnimationController& animation){current_={};age_=0;animation.reset();}
 bool hitbox_active()const{return current_.id&&age_>=current_.active_begin&&age_<current_.active_end;}
 std::uint64_t active_move()const{return current_.id;}
 unsigned age()const{return age_;}
 unsigned guard_break_damage()const{return current_.guard_break_damage;}
 unsigned damage_or(unsigned fallback)const{return current_.id&&current_.damage?current_.damage:fallback;}
 void tick(mtb::sprites::AnimationController& animation,bool moving=false,bool running=false){
 if(current_.id&&++age_>=current_.duration){current_={};age_=0;animation.finish_attack(moving,running);}
 }
};
}
