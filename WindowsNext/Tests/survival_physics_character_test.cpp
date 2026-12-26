#include <map>
#include <cmath>
#include "../Source/Core/stage_physics_bridge.hpp"
struct FakePhysics {
 std::map<std::uint64_t,mtb::stage::PhysicsBodyState> bodies;
 bool fail_step=false;
 mtb::stage::PhysicsCallbacks callbacks() {
  mtb::stage::PhysicsCallbacks c;
  c.ready=[](){return true;};
  c.add_body=[this](const auto& b){return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](auto id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=x;i->second.vy=y;return true;};
  c.set_position=[this](auto id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](auto id){return bodies.erase(id)==1;};
  c.step=[this](double dt){if(fail_step)return false;for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};
  c.read_body=[this](auto id,auto& out){auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;};
  c.clear=[this](){bodies.clear();};
  return c;
 }
};

#include "../Source/Core/survival_physics_character.hpp"
int main(){
 using namespace mtb;
 FakePhysics provider;stage::PhysicsBridge bridge;
 if(!bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()))return 1;
 survival::PhysicsCharacter player;
 if(!player.attach(bridge,202,.5,.5))return 2;
 stage::InteractiveStage world;stage::InteractiveObject wall;
 wall.visual.id=60;wall.visual.bounds={1,-1,.1,2};wall.kind=stage::ObjectKind::Static;
 if(!world.add(wall))return 3;
 survival::ControlPolicy controls;survival::CameraPolicy camera;
 if(!controls.select(survival::ControlStyle::Modern))return 4;
 survival::ControlInput input;input.move_x=1;
 if(!player.prepare(bridge,controls,camera,input,.25))return 5;
 if(!bridge.advance(.25))return 6;
 if(!player.resolve_after_world_step(bridge,world,.25))return 7;
 if(std::abs(player.pose().x-.5)>1e-8||player.pose().y!=0)return 8;
 if(!player.detach(bridge)||!provider.bodies.empty())return 9;

 // Failed prepared frame restores camera/heading pose and provider velocity.
 survival::PhysicsCharacter rollback;
 rollback.pose().x=3.0;rollback.pose().y=4.0;rollback.pose().heading=25.0;
 rollback.pose().camera_yaw=15.0;rollback.pose().camera_pitch=5.0;
 if(!rollback.attach(bridge,203,.5,.5))return 10;
 const auto before_pose=rollback.pose();
 survival::ControlInput look_move;look_move.move_x=1;look_move.look_x=0.75;look_move.look_y=-0.5;
 if(!rollback.prepare(bridge,controls,camera,look_move,.2))return 11;
 provider.fail_step=true;
 if(bridge.advance(.2))return 12;
 if(!rollback.cancel(bridge))return 13;
 provider.fail_step=false;
 const auto after_pose=rollback.pose();
 if(after_pose.x!=before_pose.x||after_pose.y!=before_pose.y||
    after_pose.heading!=before_pose.heading||after_pose.camera_yaw!=before_pose.camera_yaw||
    after_pose.camera_pitch!=before_pose.camera_pitch)return 14;
 const auto restored_body=provider.bodies.at(203);
 if(restored_body.x!=before_pose.x||restored_body.y!=before_pose.y||
    restored_body.vx!=0||restored_body.vy!=0)return 15;
 if(!rollback.detach(bridge))return 16;

 return 0;
}
