#include "../Source/Core/fighting_damage.hpp"
using namespace mtb::fighting;
int main(){
 HitboxWorld w; if(!w.add({1,{0,0,10,10},0,true,true},1,HitboxRole::Attack)||!w.add({2,{1,1,10,10},0,true,true},2,HitboxRole::Hurt))return 1;
 MoveExecution m;mtb::sprites::AnimationController a;m.add({1,4,1,3});m.start(1,a);
 AttackDamage d;std::vector<DamageTarget> t{{2,{100,false}}};
 if(d.resolve(m,w,1,40,t))return 2;
 m.tick(a);if(d.resolve(m,w,1,40,t)!=1||t[0].health.hp!=60||d.hits()!=1)return 3;
 if(d.resolve(m,w,1,40,t))return 4;
 d.begin_move();t[0].health.blocking=true;if(d.resolve(m,w,1,40,t)!=1||t[0].health.hp!=50||d.hits()!=1)return 5;
 return 0;
}
