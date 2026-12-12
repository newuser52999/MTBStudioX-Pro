#include "../Source/Core/stage_physics_bridge.hpp"
#include <map>
int main(){using namespace mtb::stage;std::map<uint64_t,PhysicsBodyState> bodies;unsigned steps=0,clears=0;
 PhysicsCallbacks cb;cb.ready=[](){return true;};cb.add_body=[&](const auto& b){return bodies.emplace(b.object_id,b).second;};cb.set_velocity=[&](uint64_t id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=x;i->second.vy=y;return true;};cb.step=[&](double dt){++steps;for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};cb.read_body=[&](uint64_t id,auto& out){auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;};cb.clear=[&](){bodies.clear();++clears;};
 PhysicsBridge bridge;if(!bridge.select(PhysicsProvider::MTBX,cb)||bridge.provider()!=PhysicsProvider::MTBX)return 1;
 if(bridge.select(PhysicsProvider::PhysX,cb)||!bridge.add_body({1,0,0,60,0})||!bridge.set_velocity(1,60,0)||!bridge.advance(1.0/30.0)||steps!=2)return 2;
 PhysicsBodyState state;if(!bridge.read(1,state)||state.x<1.99||state.x>2.01)return 3;
 if(bridge.advance(-1)||bridge.add_body({0,0,0,0,0}))return 4;bridge.reset();if(bridge.provider()!=PhysicsProvider::None||clears!=1)return 5;return 0;}
