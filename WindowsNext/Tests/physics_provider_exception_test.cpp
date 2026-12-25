// A physics provider (MTBX, PhysX or an external one) may throw from any
// callback. PhysicsBridge must turn every throw into a refused call, so the
// exception never crosses the play window's timer procedure, and must keep
// its own bookkeeping consistent. Before this test, a throwing set_position
// escaped advance_platforms_with_passengers (a lift carrying the player) and a
// throwing clear escaped select(None).
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>
#include "../Source/Core/stage_physics_bridge.hpp"
#include "../Source/Core/platformer_physics_character.hpp"

// Keep every regression check active in Release/NDEBUG builds.
#define MTB_TEST_REQUIRE(...) do { if(!static_cast<bool>((__VA_ARGS__))) { \
    std::fprintf(stderr,"%s:%d: test requirement failed: %s\n",__FILE__,__LINE__,#__VA_ARGS__); \
    std::abort(); } } while(false)

using namespace mtb;

namespace {

struct ThrowingPhysics {
 std::map<std::uint64_t,stage::PhysicsBodyState> bodies;
 bool throw_ready=false,throw_add=false,throw_velocity=false,throw_position=false,
      throw_remove=false,throw_step=false,throw_read=false,throw_clear=false;
 int clears=0;
 stage::PhysicsCallbacks callbacks() {
  stage::PhysicsCallbacks c;
  c.ready=[this](){if(throw_ready)throw std::runtime_error("ready");return true;};
  c.add_body=[this](const stage::PhysicsBodyState& b){if(throw_add)throw std::runtime_error("add");return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](std::uint64_t id,double x,double y){if(throw_velocity)throw std::runtime_error("velocity");auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=x;i->second.vy=y;return true;};
  c.set_position=[this](std::uint64_t id,double x,double y){if(throw_position)throw std::runtime_error("position");auto i=bodies.find(id);if(i==bodies.end())return false;i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](std::uint64_t id){if(throw_remove)throw std::runtime_error("remove");return bodies.erase(id)==1;};
  c.step=[this](double dt){if(throw_step)throw std::runtime_error("step");for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};
  c.read_body=[this](std::uint64_t id,stage::PhysicsBodyState& out){if(throw_read)throw std::runtime_error("read");auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;};
  c.clear=[this](){++clears;if(throw_clear)throw std::runtime_error("clear");bodies.clear();};
  return c;
 }
};

constexpr std::uint64_t player=7,lift=40,pickup=60;
constexpr double frame=1.0/60.0;

// A lift moving right at 60 units a second, the player standing on it.
stage::InteractiveStage lift_world() {
 stage::InteractiveStage world;
 stage::InteractiveObject platform;
 platform.visual.id=lift;platform.visual.bounds={0,100,100,10};
 platform.kind=stage::ObjectKind::Platform;
 MTB_TEST_REQUIRE(world.add(platform));
 MTB_TEST_REQUIRE(world.configure_platform(lift,0,100,400,100,60,true));
 return world;
}

void riding_lift(stage::PhysicsBridge& bridge,ThrowingPhysics& fake,stage::InteractiveStage& world) {
 MTB_TEST_REQUIRE(bridge.select(stage::PhysicsProvider::External,fake.callbacks()));
 MTB_TEST_REQUIRE(bridge.register_character({player,20,80,0,0}));
 MTB_TEST_REQUIRE(bridge.attach_character_to_platform(world,player,lift,{20,80,10,20}));
}

void carrying_player_with_throwing_position() {
 ThrowingPhysics fake;stage::PhysicsBridge bridge;auto world=lift_world();
 riding_lift(bridge,fake,world);
 // A normal carry first: the player moves with the lift.
 MTB_TEST_REQUIRE(bridge.advance_platforms_with_passengers(world,frame));
 stage::PhysicsBodyState body;
 MTB_TEST_REQUIRE(bridge.read_character(player,body));
 const double lift_x=world.find(lift)->visual.bounds.x;
 MTB_TEST_REQUIRE(lift_x>0&&std::abs(body.x-(20+lift_x))<1e-9);
 // Now the provider throws while the player is being carried.
 fake.throw_position=true;
 bool threw=false,ok=true;
 try{ok=bridge.advance_platforms_with_passengers(world,frame);}catch(...){threw=true;}
 MTB_TEST_REQUIRE(!threw&&!ok);
 // All or nothing: the lift did not move without its passenger.
 MTB_TEST_REQUIRE(world.find(lift)->visual.bounds.x==lift_x);
 // The bridge still works once the provider stops throwing.
 fake.throw_position=false;
 MTB_TEST_REQUIRE(bridge.advance_platforms_with_passengers(world,frame));
 MTB_TEST_REQUIRE(bridge.read_character(player,body));
 MTB_TEST_REQUIRE(std::abs(body.x-(20+world.find(lift)->visual.bounds.x))<1e-9);
 // A throwing read is refused too (it was already caught inside read()).
 fake.throw_read=true;
 threw=false;
 try{ok=bridge.advance_platforms_with_passengers(world,frame);}catch(...){threw=true;}
 MTB_TEST_REQUIRE(!threw&&!ok);
}

void releasing_provider_with_throwing_clear() {
 ThrowingPhysics fake;stage::PhysicsBridge bridge;auto world=lift_world();
 riding_lift(bridge,fake,world);
 fake.throw_clear=true;
 bool threw=false,ok=false;
 try{ok=bridge.select(stage::PhysicsProvider::None,{});}catch(...){threw=true;}
 MTB_TEST_REQUIRE(!threw&&ok);
 MTB_TEST_REQUIRE(fake.clears==1);
 MTB_TEST_REQUIRE(bridge.provider()==stage::PhysicsProvider::None);
 // Nothing of the old provider is left: no character, no passenger.
 stage::PhysicsBodyState body;
 MTB_TEST_REQUIRE(!bridge.read_character(player,body));
 MTB_TEST_REQUIRE(!bridge.detach_character_from_platform(player));
 MTB_TEST_REQUIRE(!bridge.advance_platforms_with_passengers(world,frame));
 // A new provider can be chosen and the same ids registered again.
 ThrowingPhysics next;
 MTB_TEST_REQUIRE(bridge.select(stage::PhysicsProvider::MTBX,next.callbacks()));
 MTB_TEST_REQUIRE(bridge.register_character({player,20,80,0,0}));
 MTB_TEST_REQUIRE(bridge.attach_character_to_platform(world,player,lift,{20,80,10,20}));
 // reset() with a throwing clear was already safe; check it stays so.
 next.throw_clear=true;
 threw=false;
 try{bridge.reset();}catch(...){threw=true;}
 MTB_TEST_REQUIRE(!threw&&bridge.provider()==stage::PhysicsProvider::None);
}

// Every other call already caught throws; keep it that way.
void every_other_call_refuses_a_throw() {
 auto attempt=[](auto&& call){bool threw=false,ok=true;try{ok=call();}catch(...){threw=true;}MTB_TEST_REQUIRE(!threw);return ok;};
 {
  ThrowingPhysics fake;fake.throw_ready=true;stage::PhysicsBridge bridge;
  MTB_TEST_REQUIRE(!attempt([&]{return bridge.select(stage::PhysicsProvider::PhysX,fake.callbacks());}));
  MTB_TEST_REQUIRE(bridge.provider()==stage::PhysicsProvider::None);
 }
 ThrowingPhysics fake;stage::PhysicsBridge bridge;auto world=lift_world();
 riding_lift(bridge,fake,world);
 fake.throw_add=true;
 MTB_TEST_REQUIRE(!attempt([&]{return bridge.register_character({player+1,0,0,0,0});}));
 fake.throw_add=false;
 MTB_TEST_REQUIRE(bridge.register_character({player+1,0,0,0,0})); // the refused id was not kept
 fake.throw_velocity=true;
 MTB_TEST_REQUIRE(!attempt([&]{return bridge.set_character_velocity(player,1,0);}));
 fake.throw_velocity=false;
 fake.throw_position=true;
 MTB_TEST_REQUIRE(!attempt([&]{return bridge.set_character_position(player,1,0);}));
 fake.throw_position=false;
 fake.throw_step=true;
 MTB_TEST_REQUIRE(!attempt([&]{return bridge.advance(frame);}));
 fake.throw_step=false;
 fake.throw_read=true;
 stage::PhysicsBodyState body;
 MTB_TEST_REQUIRE(!attempt([&]{return bridge.read_character(player,body);}));
 fake.throw_read=false;
 fake.throw_remove=true;
 MTB_TEST_REQUIRE(!attempt([&]{return bridge.unregister_character(player+1);}));
 fake.throw_remove=false;
 MTB_TEST_REQUIRE(bridge.unregister_character(player+1)); // still registered after the throw
 // A thrown pickup: sync and the stage step refuse instead of throwing.
 stage::InteractiveObject ball;ball.visual.id=pickup;ball.visual.bounds={300,0,5,5};
 ball.kind=stage::ObjectKind::Pickup;ball.vx=10;
 MTB_TEST_REQUIRE(world.add(ball));
 fake.throw_add=true;
 MTB_TEST_REQUIRE(!attempt([&]{return bridge.advance_stage(world,frame);}));
 fake.throw_add=false;
 MTB_TEST_REQUIRE(attempt([&]{return bridge.advance_stage(world,frame);}));
 fake.throw_step=true;
 MTB_TEST_REQUIRE(!attempt([&]{return bridge.advance_stage(world,frame);}));
 fake.throw_step=false;
}

// A platformer character on a lift whose provider throws: the frame fails,
// cancel() ends it and the next frame plays normally.
void platformer_frame_recovers() {
 ThrowingPhysics fake;stage::PhysicsBridge bridge;auto world=lift_world();
 MTB_TEST_REQUIRE(bridge.select(stage::PhysicsProvider::External,fake.callbacks()));
 platformer::PhysicsCharacter character;
 character.motion().x=20;character.motion().y=80;
 MTB_TEST_REQUIRE(character.attach(bridge,player,10,20));
 MTB_TEST_REQUIRE(bridge.attach_character_to_platform(world,player,lift,{20,80,10,20}));
 fake.throw_position=true;
 bool threw=false,ok=true;
 try{ok=bridge.advance_platforms_with_passengers(world,frame);}catch(...){threw=true;}
 MTB_TEST_REQUIRE(!threw&&!ok);
 fake.throw_position=false;
 MTB_TEST_REQUIRE(bridge.advance_platforms_with_passengers(world,frame));
 MTB_TEST_REQUIRE(character.prepare(bridge,platformer::Tuning{},platformer::Input{},frame));
 MTB_TEST_REQUIRE(bridge.advance(frame));
 MTB_TEST_REQUIRE(character.resolve_after_world_step(bridge,world,frame));
 MTB_TEST_REQUIRE(character.support_platform()==lift);
}

// Two riders on one lift; the second cannot be moved. The first is put back
// and the lift stays, so both still stand where they stood on it.
void second_passenger_failure_rolls_back_first() {
 ThrowingPhysics fake;stage::PhysicsBridge bridge;auto world=lift_world();
 auto callbacks=fake.callbacks();
 auto inner=callbacks.set_position;
 bool refuse_second=false;
 callbacks.set_position=[&](std::uint64_t id,double x,double y){if(refuse_second&&id==player+1)return false;return inner(id,x,y);};
 MTB_TEST_REQUIRE(bridge.select(stage::PhysicsProvider::External,callbacks));
 MTB_TEST_REQUIRE(bridge.register_character({player,20,80,0,0}));
 MTB_TEST_REQUIRE(bridge.register_character({player+1,60,80,0,0}));
 MTB_TEST_REQUIRE(bridge.attach_character_to_platform(world,player,lift,{20,80,10,20}));
 MTB_TEST_REQUIRE(bridge.attach_character_to_platform(world,player+1,lift,{60,80,10,20}));
 MTB_TEST_REQUIRE(bridge.advance_platforms_with_passengers(world,frame));
 const double lift_x=world.find(lift)->visual.bounds.x;
 stage::PhysicsBodyState a,b;
 MTB_TEST_REQUIRE(bridge.read_character(player,a)&&bridge.read_character(player+1,b));
 refuse_second=true;
 MTB_TEST_REQUIRE(!bridge.advance_platforms_with_passengers(world,frame));
 MTB_TEST_REQUIRE(world.find(lift)->visual.bounds.x==lift_x);
 stage::PhysicsBodyState a2,b2;
 MTB_TEST_REQUIRE(bridge.read_character(player,a2)&&bridge.read_character(player+1,b2));
 MTB_TEST_REQUIRE(a2.x==a.x&&a2.y==a.y&&b2.x==b.x&&b2.y==b.y);
 refuse_second=false;
 MTB_TEST_REQUIRE(bridge.advance_platforms_with_passengers(world,frame));
 MTB_TEST_REQUIRE(bridge.read_character(player,a2)&&bridge.read_character(player+1,b2));
 const double moved=world.find(lift)->visual.bounds.x-lift_x;
 MTB_TEST_REQUIRE(moved>0&&std::abs(a2.x-(a.x+moved))<1e-9&&std::abs(b2.x-(b.x+moved))<1e-9);
}

} // namespace

int main() {
 carrying_player_with_throwing_position();
 releasing_provider_with_throwing_clear();
 every_other_call_refuses_a_throw();
 platformer_frame_recovers();
 second_passenger_failure_rolls_back_first();
 std::puts("physics_provider_exception_test: passed");
 return 0;
}
