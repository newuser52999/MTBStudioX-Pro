#include "../Source/Core/stage_physics_basic.hpp"
#include "../Source/Core/platformer_physics_character.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
using namespace mtb;

// One 60 Hz frame: controller, world step, then collision response.
static bool frame(platformer::PhysicsCharacter& player,stage::PhysicsBridge& bridge,
                  const stage::InteractiveStage& world,platformer::Input input){
    const double dt=1.0/60.0;
    return player.prepare(bridge,platformer::Tuning{},input,dt)&&bridge.advance(dt)&&
           player.resolve_after_world_step(bridge,world,dt);
}

// A pickup can be collected and thrown from a different position between
// two world steps. A provider body left at the old position must not pull
// it back through an unrelated target. Exercise both callback variants.
static bool release_between_steps(bool with_position, bool refuse_once){
    stage::InteractiveStage world;
    stage::InteractiveObject ball;
    ball.visual.id=1;ball.visual.bounds={0,0,2,2};ball.kind=stage::ObjectKind::Pickup;
    stage::InteractiveObject behind;
    behind.visual.id=2;behind.visual.bounds={40,10,5,10};
    behind.kind=stage::ObjectKind::Destructible;
    auto ahead=behind;ahead.visual.id=3;ahead.visual.bounds={105,30,2,2};
    if(!world.add(ball)||!world.add(behind)||!world.add(ahead))return false;
    stage::BasicPhysics physics;
    stage::PhysicsBridge bridge;
    auto callbacks=physics.callbacks();
    bool refuse=false;
    const auto position=callbacks.set_position;
    const auto add=callbacks.add_body;
    if(with_position){
        callbacks.set_position=[&](std::uint64_t id,double x,double y){
            return !refuse&&position(id,x,y);
        };
    }else{
        callbacks.set_position={};
        callbacks.add_body=[&](const stage::PhysicsBodyState& state){
            return !refuse&&add(state);
        };
    }
    if(!bridge.select(stage::PhysicsProvider::External,callbacks)||
       !bridge.sync_stage(world)||!world.pickup(1,7,{0,0,2,2})||
       !world.release(7,100,30,60,0))return false;
    const double step=1.0/60.0;
    if(refuse_once){
        refuse=true;
        if(bridge.advance_stage(world,step)||world.find(1)->visual.bounds.x!=100||
           world.find(2)->health!=100||world.find(3)->health!=100)return false;
        refuse=false;
    }
    for(int i=1;i<=4;++i){
        if(!bridge.advance_stage(world,step)||physics.size()!=1||
           world.find(1)->visual.bounds.x!=100+i||world.find(1)->visual.bounds.y!=30||
           world.find(2)->health!=100||world.find(3)->health!=(i==4?75U:100U))return false;
    }
    return world.find(1)->vx==0;
}

// A raw provider step is allowed between syncs. Repeating sync with an
// unchanged stage must not teleport a body back to its last published pose.
static bool preserve_provider_step(){
    stage::BasicPhysics physics;
    stage::PhysicsBridge bridge;
    auto callbacks=physics.callbacks();
    callbacks.set_position={};
    stage::InteractiveStage world;
    stage::InteractiveObject ball;
    ball.visual.id=4;ball.visual.bounds={0,0,2,2};
    ball.kind=stage::ObjectKind::Pickup;ball.vx=60;
    stage::PhysicsBodyState body;
    return bridge.select(stage::PhysicsProvider::External,callbacks)&&
           world.add(ball)&&bridge.sync_stage(world)&&bridge.advance(1.0/60.0)&&
           bridge.sync_stage(world)&&bridge.read(4,body)&&body.x==1&&
           bridge.advance_stage(world,1.0/60.0)&&world.find(4)->visual.bounds.x==2;
}

// A provider can reject a step, or fail after the first pickup read.
// The old frame must remain visible. Retrying the same interval must
// reach the first target once, without skipping ahead by a second tick.
static bool rejected_pickup_frame(unsigned fault,bool can_reposition){
    stage::BasicPhysics physics;
    stage::PhysicsBridge bridge;
    stage::InteractiveStage world;
    stage::InteractiveObject ball;
    ball.kind=stage::ObjectKind::Pickup;
    ball.visual.id=11;ball.visual.bounds={0,0,1,1};ball.vx=60;
    ball.previous_x=-3;ball.previous_y=-4;
    if(!world.add(ball))return false;
    ball.visual.id=12;ball.visual.bounds.y=10;
    if(!world.add(ball))return false;
    stage::InteractiveObject target;
    target.visual.id=13;target.kind=stage::ObjectKind::Destructible;
    target.visual.bounds={1.5,0,1,1};
    if(!world.add(target))return false;

    auto callbacks=physics.callbacks();
    if(!can_reposition)callbacks.set_position={};
    bool fail=true;
    const auto read=callbacks.read_body;
    callbacks.read_body=[&](std::uint64_t id,stage::PhysicsBodyState& state){
        if(!read(id,state))return false;
        if(fail&&id==12){
            if(fault==0)return false;
            if(fault==1)throw std::runtime_error("late read");
            if(fault==2)state.object_id=11;
            if(fault==3)state.x=std::numeric_limits<double>::infinity();
            if(fault==4)state.vy=10001;
        }
        return true;
    };
    const auto step=callbacks.step;
    callbacks.step=[&](double dt){
        if(fail&&fault==5)return false;
        if(fail&&fault==6){step(dt);throw std::runtime_error("after step");}
        return step(dt);
    };
    if(!bridge.select(stage::PhysicsProvider::External,callbacks))return false;
    const double tick=1.0/60.0;
    if(bridge.advance_stage(world,fault==7?-tick:tick))return false;
    for(auto id:{11U,12U}){
        const auto* o=world.find(id);
        if(!o||o->visual.bounds.x!=0||o->previous_x!=-3||o->previous_y!=-4||
           o->vx!=60||o->vy!=0)return false;
    }
    if(world.find(13)->health!=100||(fault==7&&physics.size()!=0))return false;
    fail=false;
    if(!bridge.advance_stage(world,tick)||physics.size()!=2||
       world.find(11)->visual.bounds.x!=1||world.find(12)->visual.bounds.x!=1||
       world.find(11)->vx!=0||world.find(13)->health!=75)return false;
    return bridge.advance_stage(world,tick)&&world.find(11)->visual.bounds.x==1&&
           world.find(12)->visual.bounds.x==2&&world.find(13)->health==75;
}

int main(){
    int rejected=0;
    for(bool can_reposition:{false,true})for(unsigned fault=0;fault<8;++fault){
        if(!rejected_pickup_frame(fault,can_reposition)){
            std::fprintf(stderr,"rejected pickup frame fault %u, reposition %d failed\n",
                         fault,static_cast<int>(can_reposition));
            ++rejected;
        }
    }
    if(rejected)return 40+rejected;
    stage::BasicPhysics physics;stage::PhysicsBridge bridge;
    if(!bridge.select(stage::PhysicsProvider::External,physics.callbacks()))return 1;

    stage::InteractiveStage world;
    stage::InteractiveObject floor;floor.visual.id=50;floor.visual.bounds={-100,10,200,10};
    floor.kind=stage::ObjectKind::Platform;
    stage::InteractiveObject wall;wall.visual.id=51;wall.visual.bounds={5,0,2,10};
    if(!world.add(floor)||!world.add(wall))return 2;

    platformer::PhysicsCharacter player;player.motion().y=2;
    if(!player.attach(bridge,101,1,2)||physics.size()!=1)return 3;

    // Falls under the controller's gravity and comes to rest on the floor.
    for(int i=0;i<120;++i)if(!frame(player,bridge,world,{}))return 4;
    if(!player.motion().grounded||std::abs(player.motion().y-8)>1e-6)return 5;

    // Walks right and stops at the wall.
    for(int i=0;i<120;++i)if(!frame(player,bridge,world,{1,false,false}))return 6;
    if(std::abs(player.motion().x-4)>1e-6||player.motion().vx!=0)return 7;

    // Jumps, leaves the floor and lands again.
    if(!frame(player,bridge,world,{0,true,false}))return 8;
    if(player.motion().grounded||player.motion().y>=8)return 9;
    for(int i=0;i<120;++i)if(!frame(player,bridge,world,{}))return 10;
    if(!player.motion().grounded||std::abs(player.motion().y-8)>1e-6)return 11;

    if(!player.detach(bridge)||physics.size()!=0)return 12;

    // Rising just below a platform top must not snap onto it, but falling onto it lands.
    stage::PhysicsBridge::CharacterResolution r;
    if(!bridge.register_character({9,0,0,0,0}))return 16;
    if(!bridge.resolve_character_motion(world,9,{0,8.9,1,2},{0,8.7,1,2},1.0/60.0,r)||r.grounded||r.bounds.y!=8.7)return 17;
    if(!bridge.resolve_character_motion(world,9,{0,8.5,1,2},{0,8.7,1,2},1.0/60.0,r)||r.grounded)return 18;
    if(!bridge.resolve_character_motion(world,9,{0,7.9,1,2},{0,8.2,1,2},1.0/60.0,r)||!r.grounded||r.bounds.y!=8)return 19;
    if(!bridge.unregister_character(9))return 20;

    // Sinking into a solid floor lands on it; it must not be treated as a wall.
    stage::InteractiveStage solid;stage::InteractiveObject ground;
    ground.visual.id=60;ground.visual.bounds={0,10,100,10};
    if(!solid.add(ground)||!bridge.register_character({9,20,8,0,0}))return 21;
    if(!bridge.resolve_character_motion(solid,9,{20,8,1,2},{20,8.3,1,2},1.0/60.0,r)||!r.grounded||r.bounds.x!=20||r.bounds.y!=8)return 22;
    if(!bridge.resolve_character_motion(solid,9,{20,8,1,2},{20.1,8.3,1,2},1.0/60.0,r)||!r.grounded||r.bounds.x!=20.1||r.bounds.y!=8)return 23;
    if(!bridge.unregister_character(9))return 24;

    // The provider rejects duplicates, unknown bodies and bad values.
    auto c=physics.callbacks();
    if(!c.add_body({7,0,0,1,0})||c.add_body({7,0,0,0,0})||c.add_body({0,0,0,0,0}))return 13;
    if(c.set_velocity(8,0,0)||c.set_position(7,std::nan(""),0)||c.step(-1)||c.remove_body(8))return 14;
    bridge.reset();
    if(physics.size()!=0)return 15;
    int failures=0;
    for(bool with_position:{false,true})for(bool refuse_once:{false,true})
        if(!release_between_steps(with_position,refuse_once))++failures;
    if(failures)return 30+failures;
    if(!preserve_provider_step())return 35;
    return 0;
}
