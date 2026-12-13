#include "../Source/Core/stage_objects.hpp"
#include <limits>
int main(){
 using namespace mtb::stage;
 using mtb::scene2d::Bounds;
 InteractiveStage stage;
 InteractiveObject pickup{};pickup.visual.id=1;pickup.visual.bounds={0,0,1,1};pickup.kind=ObjectKind::Pickup;
 InteractiveObject wall{};wall.visual.id=2;wall.visual.bounds={2,0,1,1};wall.kind=ObjectKind::Destructible;wall.health=50;
 if(!stage.add(pickup)||!stage.add(wall)||stage.size()!=2)return 1;
 if(stage.add(pickup)||stage.find(99))return 2;
 if(stage.query({0,0,3,2},ObjectKind::Pickup).size()!=1)return 3;
 if(!stage.pickup(1,7,{0,0,2,2})||stage.pickup(1,8,{0,0,2,2}))return 4;
 if(stage.scene().size()!=1)return 5;
 if(!stage.release(7,1,0,2,0)||stage.find(1)->carrier!=0)return 6;
 if(!stage.set_motion(1,2,0)||!stage.advance_pickups(0.25))return 7;
 bool destroyed=false;
 if(!stage.damage(2,20,destroyed)||destroyed||stage.find(2)->health!=30)return 8;
 if(!stage.damage(2,30,destroyed)||!destroyed||stage.find(2)->enabled)return 9;
 if(stage.set_enabled(2,true))return 10;
 if(!stage.move(1,4,5)||stage.find(1)->visual.bounds.x!=4)return 11;
 if(stage.move(1,std::numeric_limits<double>::infinity(),0))return 12;
 if(!stage.remove(1)||stage.remove(1)||stage.size()!=1)return 13;
 InteractiveObject door{};door.visual.id=3;door.visual.bounds={0,0,1,2};door.kind=ObjectKind::Door;
 if(!stage.add(door)||!stage.configure_door(3,true,42)||stage.set_door_open(3,true))return 14;
 if(!stage.unlock_door(3,42)||!stage.set_door_open(3,true)||!stage.advance_doors(.25)||!stage.advance_doors(.25)||!stage.door_passable(3))return 15;
 return 0;
}
