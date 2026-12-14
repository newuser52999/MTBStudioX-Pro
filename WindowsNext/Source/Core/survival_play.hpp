#pragma once
// A playable Survival Horror test level on the engine's own runtime: tank or
// modern controls, wall collision, an inventory with a key, a locked door, a
// health pickup, a stalker that hunts the player, and a way out. World units
// are metres; +y is north.
#include "survival_runtime.hpp"
#include "survival_bridge_motion.hpp"
#include "survival_inventory.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace mtb::survival {
struct SurvivalInput { double move_x=0,move_y=0; bool walk=false,use=false,swap_controls=false; };
class SurvivalPlay {
public:
 static constexpr double size=0.6;                 // the player's footprint
 static constexpr double world_w=20,world_h=12;
 static constexpr std::uint64_t key_id=1,medkit_id=2;
 struct Item { std::uint64_t id; scene2d::Bounds bounds; bool taken; };
 struct Stalker { double x,y; double speed=1.6,sight=5.0,damage=34; };
private:
 // Movement runs through the shared MTBX physics bridge (provider MTBX1). It
 // lives on the heap because the runtime keeps a callback into it, so moving
 // a SurvivalPlay never leaves that callback pointing at the old place.
 std::unique_ptr<BridgeMotion> bridge_=std::make_unique<BridgeMotion>();
 SurvivalRuntime runtime_;
 bool bridge_installed_=false;
 unsigned physics_fallbacks_=0;
 Inventory inventory_{6};
 std::vector<scene2d::Bounds> walls_;
 scene2d::Bounds door_{},exit_{};
 bool door_open_=false,won_=false,use_held_=false,swap_held_=false;
 std::vector<Item> items_;
 Stalker stalker_{};
 double health_=100,hurt_cooldown_=0,accumulator_=0;
 unsigned deaths_=0;
 ControlStyle style_=ControlStyle::ClassicTank;
 const char* message_="";
 double message_time_=0;
 void say(const char* text){message_=text;message_time_=3;}
 bool place_start(){
  runtime_.player()=CharacterPose{};
  runtime_.player().x=1.5;runtime_.player().y=1.5;
  stalker_=Stalker{};stalker_.x=15.5;stalker_.y=8.5;
  hurt_cooldown_=1.0;
  return true;
 }
 std::vector<scene2d::Bounds> solids()const{
  auto all=walls_;
  if(!door_open_)all.push_back(door_);
  return all;
 }
 scene2d::Bounds body()const{return {runtime_.player().x,runtime_.player().y,size,size};}
 static double distance(const scene2d::Bounds& a,const scene2d::Bounds& b){
  return std::hypot(a.x+a.width/2-b.x-b.width/2,a.y+a.height/2-b.y-b.height/2);
 }
 // The stalker walks straight at the player once it can see them, sliding
 // along walls like the player does, and keeps to its corner otherwise.
 void move_stalker(double dt){
  const auto me=body();
  const scene2d::Bounds them{stalker_.x,stalker_.y,size,size};
  const double gap=distance(me,them);
  if(gap>stalker_.sight||gap<0.01)return;
  const double dx=(me.x-them.x)/gap*stalker_.speed*dt,dy=(me.y-them.y)/gap*stalker_.speed*dt;
  const auto blocked=[&](double x,double y){
   const scene2d::Bounds next{x,y,size,size};
   for(const auto& wall:solids())if(next.intersects(wall))return true;
   return false;
  };
  if(!blocked(stalker_.x+dx,stalker_.y))stalker_.x+=dx;
  if(!blocked(stalker_.x,stalker_.y+dy))stalker_.y+=dy;
 }
public:
 SurvivalPlay(){bridge_installed_=bridge_->install(runtime_.motion_providers());reset();}
 bool reset(){
  if(bridge_installed_)runtime_.motion_providers().select(PhysicsProvider::MTBX1);
  walls_.clear();items_.clear();inventory_=Inventory{6};
  door_open_=won_=use_held_=swap_held_=false;
  health_=100;accumulator_=0;deaths_=0;message_="";message_time_=0;
  // Outer walls.
  walls_.push_back({0,0,world_w,0.5});walls_.push_back({0,world_h-0.5,world_w,0.5});
  walls_.push_back({0,0,0.5,world_h});walls_.push_back({world_w-0.5,0,0.5,world_h});
  // Hall (west) | study (middle) | cellar door to the east wing.
  walls_.push_back({7,0,0.5,5});walls_.push_back({7,7,0.5,5});    // hall to study, gap at y 5..7
  walls_.push_back({13,0,0.5,4});walls_.push_back({13,6,0.5,6});  // study to east wing, door at y 4..6
  walls_.push_back({9,8,3,0.5});                                   // a bookcase in the study
  door_={13,4,0.5,2};
  exit_={18.5,1,1,2};
  items_.push_back({key_id,{10,10,0.4,0.4},false});
  items_.push_back({medkit_id,{3,9,0.4,0.4},false});
  style_=ControlStyle::ClassicTank;
  runtime_.controls().select(style_);
  return place_start();
 }
 // Fixed 60 Hz steps; a button press is acted on once.
 // A stick axis that reads as NaN or infinity (a glitching pad) counts as
 // centred, so one bad reading does not end the level.
 bool update(double seconds,const SurvivalInput& raw){
  if(!std::isfinite(seconds)||seconds<0)return false;
  SurvivalInput input=raw;
  if(!std::isfinite(input.move_x))input.move_x=0;
  if(!std::isfinite(input.move_y))input.move_y=0;
  const bool use=input.use&&!use_held_,swap=input.swap_controls&&!swap_held_;
  use_held_=input.use;swap_held_=input.swap_controls;
  if(swap){
   style_=style_==ControlStyle::ClassicTank?ControlStyle::Modern:ControlStyle::ClassicTank;
   runtime_.controls().select(style_);
  }
  if(use)use_nearby();
  accumulator_+=(std::min)(seconds,0.1);
  const double dt=1.0/60.0;
  while(accumulator_>=dt){accumulator_-=dt;if(!step(dt,input))return false;}
  return true;
 }
 bool step(double dt,const SurvivalInput& input){
  message_time_=(std::max)(0.0,message_time_-dt);
  if(won_)return true;
  ControlInput controls;
  controls.move_x=input.move_x;controls.move_y=input.move_y;controls.walk=input.walk;
  if(!runtime_.advance(controls,dt,size,size,solids())){
   // The physics bridge refused this step: finish it with the built-in scene
   // motion and stay on that for the rest of the level, rather than restarting.
   auto& motion=runtime_.motion_providers();
   if(motion.selected()==PhysicsProvider::SceneFallback||!motion.select(PhysicsProvider::SceneFallback))return false;
   if(!runtime_.advance(controls,dt,size,size,solids()))return false;
   ++physics_fallbacks_;
  }
  for(auto& item:items_){
   if(item.taken||!body().intersects(item.bounds))continue;
   if(item.id==key_id&&inventory_.add(key_id,1,1,true)){item.taken=true;runtime_.notify_item_pickup();say("Picked up the cellar key.");}
   if(item.id==medkit_id&&inventory_.add(medkit_id,1,3)){item.taken=true;runtime_.notify_item_pickup();say("Picked up a medkit.");}
  }
  move_stalker(dt);
  hurt_cooldown_=(std::max)(0.0,hurt_cooldown_-dt);
  if(hurt_cooldown_<=0&&body().intersects({stalker_.x,stalker_.y,size,size})){
   health_-=stalker_.damage;hurt_cooldown_=1.0;runtime_.notify_threat();
   if(health_<=0){++deaths_;health_=100;say("You were caught. Back to the hall.");return place_start();}
   say("It caught you!");
  }
  if(body().intersects(exit_)){won_=true;say("You escaped.");}
  return true;
 }
 // E or the A button: opens the door next to you with the key, or uses a medkit.
 void use_nearby(){
  const auto me=body();
  const scene2d::Bounds reach{me.x-0.6,me.y-0.6,me.width+1.2,me.height+1.2};
  const bool at_door=!door_open_&&reach.intersects(door_);
  if(at_door&&inventory_.use_key(key_id)){door_open_=true;runtime_.notify_door();say("The cellar door opens.");return;}
  // Without the key, a hurt player at the door still gets to heal.
  if(health_<100&&inventory_.count(medkit_id)&&inventory_.remove(medkit_id,1)){
   health_=(std::min)(100.0,health_+50);say("You patch yourself up.");return;
  }
  say(at_door?"Locked. There must be a key somewhere.":"Nothing to use here.");
 }
 const CharacterPose& player()const{return runtime_.player();}
 const Inventory& inventory()const{return inventory_;}
 const std::vector<scene2d::Bounds>& walls()const{return walls_;}
 const std::vector<Item>& items()const{return items_;}
 const scene2d::Bounds& door()const{return door_;}
 const scene2d::Bounds& exit()const{return exit_;}
 const Stalker& stalker()const{return stalker_;}
 bool door_open()const{return door_open_;}
 bool won()const{return won_;}
 double health()const{return health_;}
 unsigned deaths()const{return deaths_;}
 ControlStyle style()const{return style_;}
 // Which motion provider moves the player: MTBX1 (the physics bridge) unless
 // it failed, then SceneFallback. physics_fallbacks() counts those switches.
 PhysicsProvider physics()const{return runtime_.motion_providers().selected();}
 unsigned physics_fallbacks()const{return physics_fallbacks_;}
 // For tests and tools: the provider table (add a provider, select one).
 MotionProviders& motion_providers(){return runtime_.motion_providers();}
 const char* message()const{return message_time_>0?message_:"";}
 // For tests: put the player somewhere directly.
 void teleport(double x,double y){runtime_.player().x=x;runtime_.player().y=y;}
};
}
