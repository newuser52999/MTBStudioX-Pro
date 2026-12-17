// Prepared physics characters must survive a failed frame: a rejected prepare
// leaves the movement state untouched, and cancel() ends a frame whose world
// step or resolve failed so the next prepare can run.
#include <cassert>
#include <cmath>
#include <map>
#include "../Source/Core/stage_physics_bridge.hpp"
struct FakePhysics {
 std::map<std::uint64_t,mtb::stage::PhysicsBodyState> bodies;
 bool fail_velocity=false,fail_step=false,fail_position=false;
 int velocity_writes=0;
 mtb::stage::PhysicsCallbacks callbacks() {
  mtb::stage::PhysicsCallbacks c;
  c.ready=[](){return true;};
  c.add_body=[this](const auto& b){return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](auto id,double x,double y){++velocity_writes;if(fail_velocity)return false;auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=x;i->second.vy=y;return true;};
  c.set_position=[this](auto id,double x,double y){if(fail_position)return false;auto i=bodies.find(id);if(i==bodies.end())return false;i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](auto id){return bodies.erase(id)==1;};
  c.step=[this](double dt){if(fail_step)return false;for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};
  c.read_body=[this](auto id,auto& out){auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;};
  c.clear=[this](){bodies.clear();};
  return c;
 }
};
#include "../Source/Core/platformer_physics_character.hpp"
#include "../Source/Core/survival_physics_character.hpp"

using namespace mtb;
static constexpr double frame=1.0/60.0;

static stage::InteractiveStage floor_world() {
 stage::InteractiveStage world;stage::InteractiveObject floor;
 floor.visual.id=50;floor.visual.bounds={-100,10,200,10};floor.kind=stage::ObjectKind::Platform;
 assert(world.add(floor));
 return world;
}

static bool frame_ok(platformer::PhysicsCharacter& p,stage::PhysicsBridge& b,
                     const stage::InteractiveStage& w,platformer::Input in,double dt=frame) {
 return p.prepare(b,platformer::Tuning{},in,dt)&&b.advance(dt)&&p.resolve_after_world_step(b,w,dt);
}

static void settle_on_floor(platformer::PhysicsCharacter& p,stage::PhysicsBridge& b,
                            const stage::InteractiveStage& w) {
 for(int i=0;i<120&&!p.motion().grounded;++i)assert(frame_ok(p,b,w,{}));
 assert(p.motion().grounded);
 assert(std::abs(p.motion().y-5)<1e-8);
}

static void platformer_rejected_prepare_keeps_jump() {
 FakePhysics provider;stage::PhysicsBridge bridge;
 assert(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()));
 auto world=floor_world();
 platformer::PhysicsCharacter player;player.motion().y=4.9;
 assert(player.attach(bridge,101,.5,5));
 settle_on_floor(player,bridge,world);
 const auto before=player.motion();

 provider.fail_velocity=true;
 platformer::Input jump;jump.jump_pressed=true;jump.move=1;
 assert(!player.prepare(bridge,platformer::Tuning{},jump,frame));
 assert(!player.prepared());
 const auto& after=player.motion();
 assert(after.grounded==before.grounded);
 assert(after.vx==before.vx&&after.vy==before.vy);
 assert(after.jump_buffer_left==before.jump_buffer_left);
 assert(after.coyote_left==before.coyote_left);
 assert(after.x==before.x&&after.y==before.y);

 // The same press goes through once the provider accepts it.
 provider.fail_velocity=false;
 assert(frame_ok(player,bridge,world,jump));
 assert(player.motion().vy<0);
 assert(!player.motion().grounded);
 assert(player.motion().y<5);
}

static void platformer_non_finite_tuning_rejected() {
 FakePhysics provider;stage::PhysicsBridge bridge;
 assert(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()));
 auto world=floor_world();
 platformer::PhysicsCharacter player;player.motion().y=0;
 assert(player.attach(bridge,102,.5,5));
 platformer::Tuning bad;bad.run_speed=std::nan("");
 platformer::Input push;push.move=1;
 const int writes=provider.velocity_writes;
 assert(!player.prepare(bridge,bad,push,frame));
 assert(provider.velocity_writes==writes);
 assert(std::isfinite(player.motion().vx)&&std::isfinite(player.motion().vy));
 assert(player.motion().vy==0);
 // Good tuning still works afterwards.
 assert(frame_ok(player,bridge,world,{}));
 assert(player.motion().vy>0);
}

static void platformer_cancel_after_failed_step() {
 FakePhysics provider;stage::PhysicsBridge bridge;
 assert(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()));
 auto world=floor_world();
 platformer::PhysicsCharacter player;player.motion().x=1;player.motion().y=0;
 assert(player.attach(bridge,103,.5,5));

 assert(!player.cancel(bridge)); // nothing prepared yet

 platformer::Input run;run.move=1;
 assert(player.prepare(bridge,platformer::Tuning{},run,frame));
 assert(player.prepared());
 provider.fail_step=true;
 assert(!bridge.advance(frame));
 // Without cancel the character stays locked: prepare refuses forever.
 assert(!player.prepare(bridge,platformer::Tuning{},run,frame));
 provider.bodies[103].x=7; // provider moved the body part-way
 assert(player.cancel(bridge));
 assert(!player.prepared());
 assert(provider.bodies[103].x==1&&provider.bodies[103].y==0);
 assert(player.motion().x==1&&player.motion().y==0);
 assert(!player.cancel(bridge)); // only once

 provider.fail_step=false;
 assert(frame_ok(player,bridge,world,run));
 assert(player.motion().x>1);
}

static void platformer_cancel_after_failed_resolve() {
 FakePhysics provider;stage::PhysicsBridge bridge;
 assert(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()));
 auto world=floor_world();
 platformer::PhysicsCharacter player;player.motion().y=0;
 assert(player.attach(bridge,104,.5,5));
 assert(player.prepare(bridge,platformer::Tuning{},{},frame));
 assert(bridge.advance(frame));
 assert(!player.resolve_after_world_step(bridge,world,.3)); // dt out of range
 assert(player.prepared());
 assert(player.cancel(bridge));
 assert(provider.bodies[104].y==0);
 settle_on_floor(player,bridge,world);

 // A provider that refuses the position still ends the frame.
 assert(player.prepare(bridge,platformer::Tuning{},{},frame));
 provider.fail_position=true;
 assert(!player.cancel(bridge));
 assert(!player.prepared());
 provider.fail_position=false;
 assert(frame_ok(player,bridge,world,{}));
 assert(player.motion().grounded);

 // Cancel after detach is refused.
 assert(player.prepare(bridge,platformer::Tuning{},{},frame));
 assert(player.detach(bridge));
 assert(!player.cancel(bridge));
 assert(provider.bodies.empty());
}

static void survival_cancel_after_failed_step() {
 FakePhysics provider;stage::PhysicsBridge bridge;
 assert(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()));
 stage::InteractiveStage world;
 survival::PhysicsCharacter player;
 assert(player.attach(bridge,202,.5,.5));
 survival::ControlPolicy controls;survival::CameraPolicy camera;
 assert(controls.select(survival::ControlStyle::Modern));
 survival::ControlInput input;input.move_x=1;

 assert(!player.cancel(bridge));
 assert(player.prepare(bridge,controls,camera,input,.1));
 provider.fail_step=true;
 assert(!bridge.advance(.1));
 assert(!player.prepare(bridge,controls,camera,input,.1));
 provider.bodies[202].x=3;
 assert(player.cancel(bridge));
 assert(provider.bodies[202].x==0&&player.pose().x==0);
 provider.fail_step=false;
 // The bridge replays the failed step's time on the next advance.
 assert(player.prepare(bridge,controls,camera,input,.1));
 assert(bridge.advance(.1));
 assert(player.resolve_after_world_step(bridge,world,.1));
 assert(player.pose().x>.1&&player.pose().x<1);
 assert(player.detach(bridge));
}

int main() {
 platformer_rejected_prepare_keeps_jump();
 platformer_non_finite_tuning_rejected();
 platformer_cancel_after_failed_step();
 platformer_cancel_after_failed_resolve();
 survival_cancel_after_failed_step();
 return 0;
}
