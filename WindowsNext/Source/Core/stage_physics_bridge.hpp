#pragma once
#include "stage_objects.hpp"
#include <functional>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <vector>
namespace mtb::stage {
enum class PhysicsProvider {None,MTBX,PhysX,External};
struct PhysicsBodyState {uint64_t object_id=0;double x=0,y=0,vx=0,vy=0;};
struct PhysicsCallbacks {
 std::function<bool()> ready;
 std::function<bool(const PhysicsBodyState&)> add_body;
 std::function<bool(uint64_t,double,double)> set_velocity;
 std::function<bool(uint64_t)> remove_body;
 std::function<bool(double)> step;
 std::function<bool(uint64_t,PhysicsBodyState&)> read_body;
 std::function<void()> clear;
 bool complete()const{return ready&&add_body&&set_velocity&&remove_body&&step&&read_body&&clear;}
};
class PhysicsBridge {
 PhysicsProvider provider_=PhysicsProvider::None;
 PhysicsCallbacks callbacks_{};
 double accumulator_=0;
 std::vector<uint64_t> stage_body_ids_;
 std::vector<uint64_t> character_body_ids_;
 static constexpr double fixed_step_=1.0/60.0;
public:
 PhysicsProvider provider()const{return provider_;}
 bool select(PhysicsProvider provider,const PhysicsCallbacks& callbacks){
 if(provider==PhysicsProvider::None){if(provider_!=PhysicsProvider::None&&callbacks_.clear)callbacks_.clear();provider_=provider;callbacks_={};stage_body_ids_.clear();character_body_ids_.clear();accumulator_=0;return true;}
 if(provider_!=PhysicsProvider::None||!callbacks.complete())return false;
 try{if(!callbacks.ready())return false;}catch(...){return false;}
 provider_=provider;callbacks_=callbacks;accumulator_=0;return true;
 }
 bool add_body(const PhysicsBodyState& body){if(provider_==PhysicsProvider::None||!body.object_id||!std::isfinite(body.x)||!std::isfinite(body.y)||!std::isfinite(body.vx)||!std::isfinite(body.vy))return false;try{return callbacks_.add_body(body);}catch(...){return false;}}
 bool set_velocity(uint64_t id,double x,double y){if(provider_==PhysicsProvider::None||!id||!std::isfinite(x)||!std::isfinite(y))return false;try{return callbacks_.set_velocity(id,x,y);}catch(...){return false;}}
 bool advance(double dt){if(provider_==PhysicsProvider::None||!std::isfinite(dt)||dt<0||dt>.25)return false;accumulator_+=dt;unsigned steps=0;while(accumulator_>=fixed_step_&&steps<15){try{if(!callbacks_.step(fixed_step_))return false;}catch(...){return false;}accumulator_-=fixed_step_;++steps;}return accumulator_<fixed_step_;}
 bool read(uint64_t id,PhysicsBodyState& state)const{if(provider_==PhysicsProvider::None||!id)return false;try{return callbacks_.read_body(id,state)&&state.object_id==id&&std::isfinite(state.x)&&std::isfinite(state.y)&&std::isfinite(state.vx)&&std::isfinite(state.vy);}catch(...){return false;}}
 struct CharacterContact {uint64_t object_id=0;bool grounded=false,blocked_by_door=false;double hazard_damage=0;std::vector<uint64_t> hazards;};
 bool register_character(const PhysicsBodyState& body){
 if(provider_==PhysicsProvider::None||!body.object_id||std::find(character_body_ids_.begin(),character_body_ids_.end(),body.object_id)!=character_body_ids_.end()||std::find(stage_body_ids_.begin(),stage_body_ids_.end(),body.object_id)!=stage_body_ids_.end())return false;
 if(!add_body(body))return false;character_body_ids_.push_back(body.object_id);return true;
 }
 bool unregister_character(uint64_t id){
 auto i=std::find(character_body_ids_.begin(),character_body_ids_.end(),id);if(i==character_body_ids_.end())return false;
 if(!callbacks_.remove_body(id))return false;character_body_ids_.erase(i);return true;
 }
 bool set_character_velocity(uint64_t id,double vx,double vy){
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),id)==character_body_ids_.end())return false;return set_velocity(id,vx,vy);
 }
 bool read_character(uint64_t id,PhysicsBodyState& state)const{
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),id)==character_body_ids_.end())return false;return read(id,state);
 }
 // Query contacts after the selected physics provider has stepped. Character
 // bounds are supplied by the game character controller in stage coordinates.
 bool query_character_contacts(const InteractiveStage& stage,uint64_t character_id,const scene2d::Bounds& bounds,double dt,CharacterContact& result)const{
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),character_id)==character_body_ids_.end()||!bounds.valid()||bounds.width<=0||bounds.height<=0||!std::isfinite(dt)||dt<0||dt>.25)return false;
 CharacterContact next;next.object_id=character_id;
 for(const auto& o:stage.objects()){
 if(!o.enabled||o.carrier||!o.visual.collidable||!o.visual.bounds.intersects(bounds))continue;
 if(o.kind==ObjectKind::Platform&&bounds.y+bounds.height<=o.visual.bounds.y+std::max(1.0,o.visual.bounds.height*.25))next.grounded=true;
 if(o.kind==ObjectKind::Door&&!stage.door_passable(o.visual.id))next.blocked_by_door=true;
 if(o.kind==ObjectKind::Hazard){double damage=stage.hazard_damage(o.visual.id,bounds,dt);if(damage>0){next.hazards.push_back(o.visual.id);next.hazard_damage+=damage;}}
 }
 result=std::move(next);return true;
 }
 // Dynamic pickup synchronization. Callbacks must be backed by the selected
 // engine runtime; this adapter does not emulate or implement MTBX itself.
 bool sync_stage(InteractiveStage& stage){
 if(provider_==PhysicsProvider::None)return false;
 std::vector<uint64_t> current;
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
 if(!callbacks_.remove_body(*i))return false;i=stage_body_ids_.erase(i);
 }else ++i;
 }
 return true;
 }catch(...){return false;}
 }
 bool advance_stage(InteractiveStage& stage,double dt){
 if(!sync_stage(stage)||!advance(dt))return false;
 for(const auto& o:stage.objects())if(o.enabled&&!o.carrier&&o.kind==ObjectKind::Pickup&&std::find(stage_body_ids_.begin(),stage_body_ids_.end(),o.visual.id)!=stage_body_ids_.end()){
 PhysicsBodyState state;if(!read(o.visual.id,state)||!stage.move(o.visual.id,state.x,state.y)||!stage.set_motion(o.visual.id,state.vx,state.vy))return false;
 }
 return true;
 }
 void reset(){if(provider_!=PhysicsProvider::None&&callbacks_.clear)try{callbacks_.clear();}catch(...){}provider_=PhysicsProvider::None;callbacks_={};stage_body_ids_.clear();character_body_ids_.clear();accumulator_=0;}
};
}
