#include "../Source/Core/stage_physics_bridge.hpp"
#include <map>
int main(){using namespace mtb::stage;std::map<uint64_t,PhysicsBodyState> bodies;unsigned steps=0,clears=0;
 PhysicsCallbacks cb;cb.ready=[](){return true;};cb.add_body=[&](const auto& b){return bodies.emplace(b.object_id,b).second;};cb.set_velocity=[&](uint64_t id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=x;i->second.vy=y;return true;};cb.remove_body=[&](uint64_t id){return bodies.erase(id)==1;};cb.step=[&](double dt){++steps;for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};cb.read_body=[&](uint64_t id,auto& out){auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;};cb.clear=[&](){bodies.clear();++clears;};
 PhysicsBridge bridge;if(!bridge.select(PhysicsProvider::MTBX,cb)||bridge.provider()!=PhysicsProvider::MTBX)return 1;
 if(bridge.select(PhysicsProvider::PhysX,cb)||!bridge.add_body({1,0,0,60,0})||!bridge.set_velocity(1,60,0)||!bridge.advance(1.0/30.0)||steps!=2)return 2;
 PhysicsBodyState state;if(!bridge.read(1,state)||state.x<1.99||state.x>2.01)return 3;
 if(bridge.advance(-1)||bridge.add_body({0,0,0,0,0}))return 4;
 InteractiveStage contacts;InteractiveObject platform;platform.visual.id=40;platform.visual.bounds={0,10,100,10};platform.kind=ObjectKind::Platform;if(!contacts.add(platform))return 9;
 InteractiveObject hazard;hazard.visual.id=41;hazard.visual.bounds={0,0,100,100};hazard.kind=ObjectKind::Hazard;if(!contacts.add(hazard)||!contacts.configure_hazard(41,30,0,0))return 10;
 InteractiveObject door;door.visual.id=42;door.visual.bounds={0,0,100,100};door.kind=ObjectKind::Door;if(!contacts.add(door)||!contacts.configure_door(42,true,7))return 11;
 if(!bridge.register_character({77,0,0,0,0})||bridge.register_character({77,0,0,0,0})||!bridge.set_character_velocity(77,1,2))return 12;
 PhysicsBridge::CharacterContact contact;if(!bridge.query_character_contacts(contacts,77,{1,1,5,5},.1,contact)||!contact.blocked_by_door||contact.hazards.size()!=1||contact.hazard_damage<2.99||contact.hazard_damage>3.01)return 13;
 PhysicsBodyState character;PhysicsBridge::CharacterResolution resolution;InteractiveStage collision_stage;InteractiveObject floor;floor.visual.id=50;floor.visual.bounds={0,10,100,10};floor.kind=ObjectKind::Platform;if(!collision_stage.add(floor)||!bridge.resolve_character_motion(collision_stage,77,{0,0,5,5},{0,8,5,5},1.0/60.0,resolution)||!resolution.grounded||resolution.support_platform!=50||resolution.bounds.y!=5)return 15;
 if(!bridge.resolve_character_motion(contacts,77,{0,0,5,5},{1,1,5,5},.1,resolution)||resolution.hazards.size()!=1)return 16;
 if(!bridge.read_character(77,character)||character.object_id!=77||!bridge.unregister_character(77)||bridge.read_character(77,character))return 14;
 InteractiveStage stage;InteractiveObject pickup;pickup.visual.id=2;pickup.visual.bounds={0,0,4,4};pickup.kind=ObjectKind::Pickup;pickup.vx=30;if(!stage.add(pickup)||!stage.set_motion(2,30,0)||!bridge.sync_stage(stage)||!bridge.advance_stage(stage,1.0/60.0))return 5;const auto* moved=stage.find(2);if(!moved||moved->visual.bounds.x<.49||moved->visual.bounds.x>.51)return 6;if(!stage.remove(2)||!bridge.sync_stage(stage)||bodies.count(2))return 7;bridge.reset();if(bridge.provider()!=PhysicsProvider::None||clears!=1)return 8;return 0;}
