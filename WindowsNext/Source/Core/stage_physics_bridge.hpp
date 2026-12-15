#pragma once
#include "stage_objects.hpp"
#include <functional>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <vector>
#include <utility>
namespace mtb::stage {
enum class PhysicsProvider {None,MTBX,PhysX,External};
struct PhysicsBodyState {std::uint64_t object_id=0;double x=0,y=0,vx=0,vy=0;};
struct PhysicsCallbacks {
 std::function<bool()> ready;
 std::function<bool(const PhysicsBodyState&)> add_body;
 std::function<bool(std::uint64_t,double,double)> set_velocity;
 std::function<bool(std::uint64_t,double,double)> set_position;
 std::function<bool(std::uint64_t)> remove_body;
 std::function<bool(double)> step;
 std::function<bool(std::uint64_t,PhysicsBodyState&)> read_body;
 std::function<void()> clear;
 bool complete()const{return ready&&add_body&&set_velocity&&remove_body&&step&&read_body&&clear;}
};
class PhysicsBridge {
 PhysicsProvider provider_=PhysicsProvider::None;
 PhysicsCallbacks callbacks_{};
 double accumulator_=0;
 std::vector<std::uint64_t> stage_body_ids_;
 std::vector<std::uint64_t> character_body_ids_;
 struct PlatformPassenger {std::uint64_t character_id=0,platform_id=0;};
 std::vector<PlatformPassenger> platform_passengers_;
 static constexpr double fixed_step_=1.0/60.0;
public:
 PhysicsProvider provider()const{return provider_;}
 bool select(PhysicsProvider provider,const PhysicsCallbacks& callbacks){
 if(provider==PhysicsProvider::None){if(provider_!=PhysicsProvider::None&&callbacks_.clear)callbacks_.clear();provider_=provider;callbacks_={};stage_body_ids_.clear();character_body_ids_.clear();platform_passengers_.clear();accumulator_=0;return true;}
 if(provider_!=PhysicsProvider::None||!callbacks.complete())return false;
 try{if(!callbacks.ready())return false;}catch(...){return false;}
 provider_=provider;callbacks_=callbacks;accumulator_=0;return true;
 }
 bool add_body(const PhysicsBodyState& body){if(provider_==PhysicsProvider::None||!body.object_id||!std::isfinite(body.x)||!std::isfinite(body.y)||!std::isfinite(body.vx)||!std::isfinite(body.vy))return false;try{return callbacks_.add_body(body);}catch(...){return false;}}
 bool set_velocity(std::uint64_t id,double x,double y){if(provider_==PhysicsProvider::None||!id||!std::isfinite(x)||!std::isfinite(y))return false;try{return callbacks_.set_velocity(id,x,y);}catch(...){return false;}}
 bool advance(double dt){if(provider_==PhysicsProvider::None||!std::isfinite(dt)||dt<0||dt>.25)return false;accumulator_+=dt;unsigned steps=0;while(accumulator_>=fixed_step_&&steps<15){try{if(!callbacks_.step(fixed_step_))return false;}catch(...){return false;}accumulator_-=fixed_step_;++steps;}return accumulator_<fixed_step_;}
 bool read(std::uint64_t id,PhysicsBodyState& state)const{if(provider_==PhysicsProvider::None||!id)return false;try{PhysicsBodyState next;if(!callbacks_.read_body(id,next)||next.object_id!=id||!std::isfinite(next.x)||!std::isfinite(next.y)||!std::isfinite(next.vx)||!std::isfinite(next.vy))return false;state=next;return true;}catch(...){return false;}}
 struct CharacterContact {std::uint64_t object_id=0;bool grounded=false,blocked_by_door=false;double hazard_damage=0;std::vector<std::uint64_t> hazards;};
 bool register_character(const PhysicsBodyState& body){
 if(provider_==PhysicsProvider::None||!body.object_id||std::find(character_body_ids_.begin(),character_body_ids_.end(),body.object_id)!=character_body_ids_.end()||std::find(stage_body_ids_.begin(),stage_body_ids_.end(),body.object_id)!=stage_body_ids_.end())return false;
 if(!add_body(body))return false;
 character_body_ids_.push_back(body.object_id);return true;
 }
 bool unregister_character(std::uint64_t id){
 auto i=std::find(character_body_ids_.begin(),character_body_ids_.end(),id);if(i==character_body_ids_.end())return false;
 try{if(!callbacks_.remove_body(id))return false;}catch(...){return false;}
 character_body_ids_.erase(i);platform_passengers_.erase(std::remove_if(platform_passengers_.begin(),platform_passengers_.end(),[id](const auto& p){return p.character_id==id;}),platform_passengers_.end());return true;
 }
 bool attach_character_to_platform(const InteractiveStage& stage,std::uint64_t character_id,std::uint64_t platform_id,const scene2d::Bounds& bounds){
 if(!callbacks_.set_position||std::find(character_body_ids_.begin(),character_body_ids_.end(),character_id)==character_body_ids_.end())return false;
 if(std::find_if(platform_passengers_.begin(),platform_passengers_.end(),[&](const auto& p){return p.character_id==character_id;})!=platform_passengers_.end())return false;
 const auto* platform=stage.find(platform_id);if(!platform||!platform->enabled||platform->kind!=ObjectKind::Platform||!bounds.valid()||bounds.width<=0||bounds.height<=0)return false;
 const auto& b=platform->visual.bounds;
 bool horizontal=bounds.x< b.x+b.width&&b.x<bounds.x+bounds.width;
 bool standing=std::abs((bounds.y+bounds.height)-b.y)<=2.0;
 if(!horizontal||!standing)return false;
 platform_passengers_.push_back({character_id,platform_id});return true;
 }
 bool detach_character_from_platform(std::uint64_t character_id){
 auto i=std::find_if(platform_passengers_.begin(),platform_passengers_.end(),[&](const auto& p){return p.character_id==character_id;});
 if(i==platform_passengers_.end())return false;
 platform_passengers_.erase(i);return true;
 }
 // Advance kinematic platform paths and carry registered passengers by the
 // exact platform displacement without modifying their velocity.
 bool advance_platforms_with_passengers(InteractiveStage& stage,double dt){
 if(!callbacks_.set_position||!std::isfinite(dt)||dt<0||dt>.25)return false;
 struct Delta{std::uint64_t id;double x,y;};std::vector<Delta> deltas;
 for(const auto& passenger:platform_passengers_){
 const auto* platform=stage.find(passenger.platform_id);if(!platform||!platform->enabled||platform->kind!=ObjectKind::Platform)return false;
 auto i=std::find_if(deltas.begin(),deltas.end(),[&](const auto& d){return d.id==platform->visual.id;});
 if(i==deltas.end())deltas.push_back({platform->visual.id,platform->visual.bounds.x,platform->visual.bounds.y});
 }
 if(!stage.advance_platforms(dt))return false;
 for(const auto& passenger:platform_passengers_){
 const auto* platform=stage.find(passenger.platform_id);auto d=std::find_if(deltas.begin(),deltas.end(),[&](const auto& v){return v.id==passenger.platform_id;});
 if(!platform||d==deltas.end())return false;
 PhysicsBodyState state;if(!read_character(passenger.character_id,state))return false;
 double x=state.x+platform->visual.bounds.x-d->x,y=state.y+platform->visual.bounds.y-d->y;
 if(!std::isfinite(x)||!std::isfinite(y)||!callbacks_.set_position(passenger.character_id,x,y))return false;
 }
 return true;
 }
 bool set_character_velocity(std::uint64_t id,double vx,double vy){
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),id)==character_body_ids_.end())return false;
 return set_velocity(id,vx,vy);
 }
 bool set_character_position(std::uint64_t id,double x,double y){if(!callbacks_.set_position||std::find(character_body_ids_.begin(),character_body_ids_.end(),id)==character_body_ids_.end()||!std::isfinite(x)||!std::isfinite(y))return false;try{return callbacks_.set_position(id,x,y);}catch(...){return false;}}
 bool read_character(std::uint64_t id,PhysicsBodyState& state)const{
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),id)==character_body_ids_.end())return false;
 return read(id,state);
 }
 // Query contacts after the selected physics provider has stepped. Character
 // bounds are supplied by the game character controller in stage coordinates.
 bool query_character_contacts(const InteractiveStage& stage,std::uint64_t character_id,const scene2d::Bounds& bounds,double dt,CharacterContact& result)const{
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),character_id)==character_body_ids_.end()||!bounds.valid()||bounds.width<=0||bounds.height<=0||!std::isfinite(dt)||dt<0||dt>.25)return false;
 CharacterContact next;next.object_id=character_id;
 for(const auto& o:stage.objects()){
 if(!o.enabled||o.carrier||!o.visual.collidable||!o.visual.bounds.intersects(bounds))continue;
 if(o.kind==ObjectKind::Platform&&bounds.y+bounds.height<=o.visual.bounds.y+(std::max)(1.0,o.visual.bounds.height*.25))next.grounded=true;
 if(o.kind==ObjectKind::Door&&!stage.door_passable(o.visual.id))next.blocked_by_door=true;
 if(o.kind==ObjectKind::Hazard){double damage=stage.hazard_damage(o.visual.id,bounds,dt);if(damage>0){next.hazards.push_back(o.visual.id);next.hazard_damage+=damage;}}
 }
 result=std::move(next);return true;
 }
 struct CharacterResolution {scene2d::Bounds bounds{};bool hit_left=false,hit_right=false,hit_ceiling=false,grounded=false;std::uint64_t support_platform=0;double hazard_damage=0;std::vector<std::uint64_t> hazards;};
 // Axis-separated AABB response for stage geometry. The character controller
 // supplies previous and desired bounds; the selected provider remains the
 // authority for body simulation and velocity.
 bool resolve_character_motion(const InteractiveStage& stage,std::uint64_t character_id,const scene2d::Bounds& previous,const scene2d::Bounds& desired,double dt,CharacterResolution& result)const{
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),character_id)==character_body_ids_.end()||!previous.valid()||!desired.valid()||previous.width<=0||previous.height<=0||desired.width<=0||desired.height<=0||!std::isfinite(dt)||dt<0||dt>.25)return false;
 CharacterResolution next;next.bounds=desired;
 const double dx=desired.x-previous.x,dy=desired.y-previous.y;
 // Resolve horizontal movement in the direction of travel first. This avoids
 // choosing the wrong side of a thin wall when the body has crossed it.
 for(const auto& o:stage.objects()){
  if(!o.enabled||o.carrier||!o.visual.collidable||o.kind==ObjectKind::Pickup||o.kind==ObjectKind::Hazard||o.kind==ObjectKind::Platform)continue;
  if(o.kind==ObjectKind::Door&&stage.door_passable(o.visual.id))continue;
  const auto& b=o.visual.bounds;
  // Use the previous height: something the body only reaches by moving vertically
  // is a floor or ceiling for the second pass, not a wall.
  const bool vertical_overlap=previous.y<b.y+b.height&&b.y<previous.y+previous.height;
  if(!vertical_overlap)continue;
  if(dx>0&&previous.x+previous.width<=b.x&&next.bounds.x+next.bounds.width>b.x){
   next.bounds.x=b.x-next.bounds.width;next.hit_right=true;
  }else if(dx<0&&previous.x>=b.x+b.width&&next.bounds.x<b.x+b.width){
   next.bounds.x=b.x+b.width;next.hit_left=true;
  }else if(next.bounds.intersects(b)&&!previous.intersects(b)){
   const double left=next.bounds.x+next.bounds.width-b.x;
   const double right=b.x+b.width-next.bounds.x;
   if(left<=right){next.bounds.x=b.x-next.bounds.width;next.hit_right=true;}
   else{next.bounds.x=b.x+b.width;next.hit_left=true;}
  }
 }
 // Vertical sweep uses the horizontally corrected bounds, so corners slide
 // along walls and ceilings rather than tunnelling through them.
 for(const auto& o:stage.objects()){
  if(!o.enabled||o.carrier||!o.visual.collidable||o.kind==ObjectKind::Pickup||o.kind==ObjectKind::Hazard)continue;
  const auto& b=o.visual.bounds;
  if(o.kind==ObjectKind::Platform){
   const bool horizontal=next.bounds.x<b.x+b.width&&b.x<next.bounds.x+next.bounds.width;
   // Only a body moving down (or level) can land. The tolerance scales with the body
   // so small-unit levels do not snap a body up from well below the surface.
   const double tolerance=(std::min)(1.0,previous.height*.05);
   const bool crossed=dy>=0&&previous.y+previous.height<=b.y+tolerance&&next.bounds.y+next.bounds.height>=b.y;
   if(horizontal&&crossed&&next.bounds.y+next.bounds.height>b.y){
    next.bounds.y=b.y-next.bounds.height;next.grounded=true;next.support_platform=o.visual.id;
   }
   continue;
  }
  if(o.kind==ObjectKind::Door&&stage.door_passable(o.visual.id))continue;
  const bool horizontal=next.bounds.x<b.x+b.width&&b.x<next.bounds.x+next.bounds.width;
  if(!horizontal)continue;
  if(dy>0&&previous.y+previous.height<=b.y&&next.bounds.y+next.bounds.height>b.y){
   next.bounds.y=b.y-next.bounds.height;next.grounded=true;
  }else if(dy<0&&previous.y>=b.y+b.height&&next.bounds.y<b.y+b.height){
   next.bounds.y=b.y+b.height;next.hit_ceiling=true;
  }else if(next.bounds.intersects(b)&&!previous.intersects(b)){
   const double up=next.bounds.y+next.bounds.height-b.y;
   const double down=b.y+b.height-next.bounds.y;
   if(up<=down){next.bounds.y=b.y-next.bounds.height;next.grounded=true;}
   else{next.bounds.y=b.y+b.height;next.hit_ceiling=true;}
  }
 }
 for(const auto& o:stage.objects())if(o.enabled&&!o.carrier&&o.kind==ObjectKind::Hazard&&o.visual.collidable&&o.visual.bounds.intersects(next.bounds)){
  const double damage=stage.hazard_damage(o.visual.id,next.bounds,dt);
  if(damage>0){next.hazards.push_back(o.visual.id);next.hazard_damage+=damage;}
 }
 result=std::move(next);return true;
 }
 // Dynamic pickup synchronization. Callbacks must be backed by the selected
 // engine runtime; this adapter does not emulate or implement MTBX itself.
 bool sync_stage(InteractiveStage& stage){
 if(provider_==PhysicsProvider::None)return false;
 std::vector<std::uint64_t> current;
 try{
 for(const auto& o:stage.objects()){
 if(!o.enabled||o.carrier||o.kind!=ObjectKind::Pickup)continue;
 current.push_back(o.visual.id);
 if(std::find(stage_body_ids_.begin(),stage_body_ids_.end(),o.visual.id)==stage_body_ids_.end()){
 if(!add_body({o.visual.id,o.visual.bounds.x,o.visual.bounds.y,o.vx,o.vy}))return false;
 stage_body_ids_.push_back(o.visual.id);
 }else if(!set_velocity(o.visual.id,o.vx,o.vy))return false;
 }
 for(auto i=stage_body_ids_.begin();i!=stage_body_ids_.end();){
 if(std::find(current.begin(),current.end(),*i)==current.end()){
 if(!callbacks_.remove_body(*i))return false;
 i=stage_body_ids_.erase(i);
 }else ++i;
 }
 return true;
 }catch(...){return false;}
 }
 bool advance_stage(InteractiveStage& stage,double dt){
 if(!stage.snapshot_motion()||!sync_stage(stage)||!advance(dt))return false;
 for(const auto& o:stage.objects())if(o.enabled&&!o.carrier&&o.kind==ObjectKind::Pickup&&std::find(stage_body_ids_.begin(),stage_body_ids_.end(),o.visual.id)!=stage_body_ids_.end()){
 PhysicsBodyState state;if(!read(o.visual.id,state)||!stage.move(o.visual.id,state.x,state.y)||!stage.set_motion(o.visual.id,state.vx,state.vy))return false;
 }
 stage.resolve_projectile_impacts();
 return true;
 }
 void reset(){if(provider_!=PhysicsProvider::None&&callbacks_.clear)try{callbacks_.clear();}catch(...){}provider_=PhysicsProvider::None;callbacks_={};stage_body_ids_.clear();character_body_ids_.clear();platform_passengers_.clear();accumulator_=0;}
};
}
