#include "../Source/Core/fighting_hitboxes.hpp"
int main(){
 using namespace mtb;
 fighting::HitboxWorld world;
 if(!world.add({1,{0,0,4,4},0.2,true,true},1,fighting::HitboxRole::Attack))return 1;
 if(!world.add({2,{2,2,4,4},0.3,true,true},2,fighting::HitboxRole::Hurt))return 2;
 if(!world.add({3,{2,2,4,4},0.3,true,true},1,fighting::HitboxRole::Hurt))return 3;
 if(!world.add({4,{2,2,4,4},0.3,true,true},2,fighting::HitboxRole::Solid))return 4;
 if(!world.add({5,{10,10,2,2},0.3,true,true},2,fighting::HitboxRole::Hurt))return 5;
 auto hits=world.hurt_targets(1);
 if(hits.size()!=1||hits[0]!=2)return 6;
 if(!world.hurt_targets(2).empty()||!world.hurt_targets(999).empty())return 7;
 if(world.add({1,{0,0,4,4},0.2,true,true},1,fighting::HitboxRole::Attack))return 8;
 if(!world.remove(2)||!world.hurt_targets(1).empty())return 9;
 if(!world.add({6,{1,1,2,2},0.3,true,false},2,fighting::HitboxRole::Hurt))return 10;
 if(!world.hurt_targets(1).empty())return 11;
 if(world.add({7,{1,1,2,2},0.3,true,true},3,fighting::HitboxRole::Hurt))return 12;
 return 0;
}
