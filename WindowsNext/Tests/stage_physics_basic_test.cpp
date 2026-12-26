#include "../Source/Core/stage_physics_basic.hpp"
#include "../Source/Core/platformer_physics_character.hpp"
#include <cmath>
#include <limits>
using namespace mtb;

// One 60 Hz frame: controller, world step, then collision response.
static bool frame(platformer::PhysicsCharacter& player,stage::PhysicsBridge& bridge,
                  const stage::InteractiveStage& world,platformer::Input input){
    const double dt=1.0/60.0;
    return player.prepare(bridge,platformer::Tuning{},input,dt)&&bridge.advance(dt)&&
           player.resolve_after_world_step(bridge,world,dt);
}

int main(){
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
    // Finite hazard rates can still overflow when several contacts are summed.
    stage::InteractiveStage hazards;
    for(std::uint64_t id=200;id<205;++id){
        stage::InteractiveObject h;h.visual.id=id;h.visual.bounds={0,0,10,10};h.kind=stage::ObjectKind::Hazard;
        if(!hazards.add(h))return 25;
        if(!hazards.configure_hazard(id,100000,0,0))return 26;
    }
    auto hazard_items=hazards.objects();
    for(auto& item:hazard_items)if(item.kind==stage::ObjectKind::Hazard)
        item.damage_per_second=(std::numeric_limits<double>::max)();
    if(!hazards.replace_all(hazard_items)||!bridge.register_character({10,1,1,0,0}))return 27;
    stage::PhysicsBridge::CharacterContact contact;
    if(!bridge.query_character_contacts(hazards,10,{1,1,1,1},.25,contact)||
       !std::isfinite(contact.hazard_damage)||
       contact.hazard_damage!=(std::numeric_limits<double>::max)())return 28;
    stage::PhysicsBridge::CharacterResolution hazard_resolution;
    if(!bridge.resolve_character_motion(hazards,10,{1,1,1,1},{1,1,1,1},.25,hazard_resolution)||
       !std::isfinite(hazard_resolution.hazard_damage)||
       hazard_resolution.hazard_damage!=(std::numeric_limits<double>::max)())return 29;
    if(!bridge.unregister_character(10))return 30;

    // Collision tolerances must scale with tiny world units, not impose a 1-unit floor.
    stage::InteractiveStage micro_world;
    stage::InteractiveObject micro_wall;
    micro_wall.visual.id=901;
    micro_wall.visual.bounds={5e-19,-1e-18,1e-18,3e-18};
    if(!micro_world.add(micro_wall)||!bridge.register_character({11,-1e-18,0,0,0}))return 31;
    stage::PhysicsBridge::CharacterResolution micro_result;
    if(!bridge.resolve_character_motion(micro_world,11,
        {-1e-18,0,1e-18,1e-18},{1e-18,0,1e-18,1e-18},1.0/60.0,micro_result)||
        !micro_result.hit_right||std::abs(micro_result.bounds.x-(-5e-19))>1e-32)return 32;
    if(!bridge.unregister_character(11))return 33;

    // Sweep collision edge arithmetic over 281 decimal scales without a fixed-unit epsilon.
    if(!bridge.register_character({12,0,0,0,0}))return 34;
    for(int exponent=-140;exponent<=140;++exponent){
        const double scale=std::pow(10.0,static_cast<double>(exponent));
        stage::InteractiveStage scaled_world;
        stage::InteractiveObject scaled_wall;
        scaled_wall.visual.id=902;
        scaled_wall.visual.bounds={0.5*scale,-scale,scale,3.0*scale};
        if(!scaled_world.add(scaled_wall))return 35;
        const stage::scene2d::Bounds from{-scale,0,scale,scale};
        const stage::scene2d::Bounds desired{scale,0,scale,scale};
        stage::PhysicsBridge::CharacterResolution scaled_result;
        if(!bridge.resolve_character_motion(scaled_world,12,from,desired,1.0/60.0,scaled_result)||
           !scaled_result.hit_right||
           std::abs(scaled_result.bounds.x+0.5*scale)>32.0*std::numeric_limits<double>::epsilon()*scale)
            return 36;
    }
    if(!bridge.unregister_character(12))return 37;

    bridge.reset();
    if(physics.size()!=0)return 15;
    return 0;
}
