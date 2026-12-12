#include "../Source/Core/fighting_move_execution.hpp"
int main(){
 mtb::fighting::MoveExecution e;mtb::sprites::AnimationController a;
 if(!e.add({1,4,1,3})||!e.start(1,a)||!a.attack_active()||e.hitbox_active())return 1;
 e.tick(a);if(!e.hitbox_active()||e.start(1,a))return 2;
 e.tick(a);e.tick(a);if(e.hitbox_active())return 3;
 e.tick(a,true,false);if(e.active_move()||a.attack_active()||a.state()!=mtb::sprites::AnimationState::walk)return 4;
 return 0;
}
