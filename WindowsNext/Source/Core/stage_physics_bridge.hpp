#pragma once
#include "stage_objects.hpp"
#include "frame_countdown.hpp"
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
 // Compare against the last stage pose, not a live provider read. The
 // provider may already have stepped independently since the last sync.
 struct StageBody {
  std::uint64_t id;
  double x,y;
  double vx=0,vy=0;
  bool needs_pose=false;
 };
 std::vector<StageBody> stage_bodies_;
 auto stage_body(std::uint64_t id){
  return std::find_if(stage_bodies_.begin(),stage_bodies_.end(),
   [id](const StageBody& body){return body.id==id;});
 }
 std::vector<std::uint64_t> character_body_ids_;
 // Synchronization and readback must agree on ownership. A shared ID
 // belongs to the character and has no pickup registration to read.
 bool simulated_pickup(const InteractiveObject& o)const{
  return o.enabled&&!o.carrier&&o.kind==ObjectKind::Pickup&&
   std::find(character_body_ids_.begin(),character_body_ids_.end(),o.visual.id)==character_body_ids_.end();
 }
 struct PlatformPassenger {std::uint64_t character_id=0,platform_id=0;};
 std::vector<PlatformPassenger> platform_passengers_;
 // How far each platform went up in the platform step before this world step,
 // and where its top is now. Dropped when a world step has no platform step.
 struct PlatformRise {std::uint64_t id=0;double top=0,rise=0;};
 std::vector<PlatformRise> platform_rises_;
 bool platform_rises_fresh_=false;
 double platform_rise(const InteractiveObject& platform)const{
 for(const auto& r:platform_rises_)if(r.id==platform.visual.id)return r.top==platform.visual.bounds.y?r.rise:0;
 return 0;
 }
 static bool active_collision(const InteractiveObject& o){
 return o.enabled&&!o.carrier&&o.visual.collidable;
 }
 // Match scene2d's represented-area contract: positive stored dimensions
 // alone do not guarantee a nonempty physical rectangle at large coordinates.
 static bool blocks(const InteractiveStage& stage,const InteractiveObject& o){
 if(!active_collision(o)||o.kind==ObjectKind::Pickup||o.kind==ObjectKind::Hazard||o.kind==ObjectKind::Platform||!o.visual.bounds.has_area())return false;
 return o.kind!=ObjectKind::Door||!stage.door_passable(o.visual.id);
 }
 static constexpr double fixed_step_=1.0/60.0;
 // A few rounding steps at the size of the numbers compared.
 static double edge_tolerance(double a,double b){return 4*2.220446049250313e-16*(std::max)({1.0,std::abs(a),std::abs(b)});}
 // a is clearly before b: not merely equal to it after rounding.
 static bool before(double a,double b){return a<b-edge_tolerance(a,b);}
 // Overlap by more than rounding.
 static bool overlapping(const scene2d::Bounds& a,const scene2d::Bounds& b){
  return before(a.x,b.x+b.width)&&before(b.x,a.x+a.width)&&before(a.y,b.y+b.height)&&before(b.y,a.y+a.height);
 }
 // The largest start whose far edge (start + size) does not pass edge.
 static double flush_before(double edge,double size){
  double start=edge-size;
  while(start+size>edge)start=std::nextafter(start,-HUGE_VAL);
  return start;
 }
public:
 PhysicsProvider provider()const{return provider_;}
 bool select(PhysicsProvider provider,const PhysicsCallbacks& callbacks){
 // A provider whose clear throws is still let go: the bridge is empty either way.
 if(provider==PhysicsProvider::None){if(provider_!=PhysicsProvider::None&&callbacks_.clear)try{callbacks_.clear();}catch(...){}provider_=provider;callbacks_={};stage_bodies_.clear();character_body_ids_.clear();platform_passengers_.clear();platform_rises_.clear();platform_rises_fresh_=false;accumulator_=0;return true;}
 if(provider_!=PhysicsProvider::None||!callbacks.complete())return false;
 try{if(!callbacks.ready())return false;}catch(...){return false;}
 provider_=provider;callbacks_=callbacks;accumulator_=0;return true;
 }
 bool add_body(const PhysicsBodyState& body){if(provider_==PhysicsProvider::None||!body.object_id||!std::isfinite(body.x)||!std::isfinite(body.y)||!std::isfinite(body.vx)||!std::isfinite(body.vy))return false;try{return callbacks_.add_body(body);}catch(...){return false;}}
 bool set_velocity(std::uint64_t id,double x,double y){if(provider_==PhysicsProvider::None||!id||!std::isfinite(x)||!std::isfinite(y))return false;try{return callbacks_.set_velocity(id,x,y);}catch(...){return false;}}
 bool advance(double dt){if(provider_==PhysicsProvider::None||!std::isfinite(dt)||dt<0||dt>.25)return false;if(!platform_rises_fresh_)platform_rises_.clear();platform_rises_fresh_=false;accumulator_+=dt;unsigned steps=0;
 // A refused (or throwing) step drops the time still queued. Keeping it ran
 // the whole backlog on the next frame: up to 15 steps at once, a visible jump,
 // and with slow (0.25 s) frames every later call failed. dt <= 0.25 and a
 // remainder under one step need at most 15 steps, so the cap below only
 // guards against a backlog building up; it is dropped too.
 while(mtb::gameplay::reached(accumulator_,fixed_step_)&&steps<15){bool stepped=false;try{stepped=callbacks_.step(fixed_step_);}catch(...){}if(!stepped){accumulator_=0;return false;}accumulator_-=fixed_step_;++steps;}
 if(mtb::gameplay::reached(accumulator_,fixed_step_)){accumulator_=0;return false;}
 return true;}
 bool read(std::uint64_t id,PhysicsBodyState& state)const{if(provider_==PhysicsProvider::None||!id)return false;try{PhysicsBodyState next;if(!callbacks_.read_body(id,next)||next.object_id!=id||!std::isfinite(next.x)||!std::isfinite(next.y)||!std::isfinite(next.vx)||!std::isfinite(next.vy))return false;state=next;return true;}catch(...){return false;}}
 struct CharacterContact {std::uint64_t object_id=0;bool grounded=false,blocked_by_door=false;double hazard_damage=0;std::vector<std::uint64_t> hazards;};
 bool register_character(const PhysicsBodyState& body){
 if(provider_==PhysicsProvider::None||!body.object_id||std::find(character_body_ids_.begin(),character_body_ids_.end(),body.object_id)!=character_body_ids_.end()||stage_body(body.object_id)!=stage_bodies_.end())return false;
 if(!add_body(body))return false;character_body_ids_.push_back(body.object_id);return true;
 }
 bool unregister_character(std::uint64_t id){
 auto i=std::find(character_body_ids_.begin(),character_body_ids_.end(),id);if(i==character_body_ids_.end())return false;
 try{if(!callbacks_.remove_body(id))return false;}catch(...){return false;}
 character_body_ids_.erase(i);platform_passengers_.erase(std::remove_if(platform_passengers_.begin(),platform_passengers_.end(),[id](const auto& p){return p.character_id==id;}),platform_passengers_.end());return true;
 }
 bool attach_character_to_platform(const InteractiveStage& stage,std::uint64_t character_id,std::uint64_t platform_id,const scene2d::Bounds& bounds){
 if(!callbacks_.set_position||std::find(character_body_ids_.begin(),character_body_ids_.end(),character_id)==character_body_ids_.end())return false;
 if(std::find_if(platform_passengers_.begin(),platform_passengers_.end(),[&](const auto& p){return p.character_id==character_id;})!=platform_passengers_.end())return false;
 const auto* platform=stage.find(platform_id);if(!platform||!active_collision(*platform)||platform->kind!=ObjectKind::Platform||!bounds.has_area()||!platform->visual.bounds.has_area())return false;
 const auto& b=platform->visual.bounds;
 bool horizontal=bounds.x< b.x+b.width&&b.x<bounds.x+bounds.width;
 bool standing=std::abs((bounds.y+bounds.height)-b.y)<=2.0;
 if(!horizontal||!standing)return false;
 platform_passengers_.push_back({character_id,platform_id});return true;
 }
 bool detach_character_from_platform(std::uint64_t character_id){
 auto i=std::find_if(platform_passengers_.begin(),platform_passengers_.end(),[&](const auto& p){return p.character_id==character_id;});
 if(i==platform_passengers_.end())return false;platform_passengers_.erase(i);return true;
 }
 // Advance kinematic platform paths and carry registered passengers by the
 // exact platform displacement without modifying their velocity. A provider
 // that throws while a passenger is moved fails the step like a refusal, as in
 // every other call here, so the exception never reaches the play window.
 bool advance_platforms_with_passengers(InteractiveStage& stage,double dt){
 if(provider_==PhysicsProvider::None||!callbacks_.set_position||!std::isfinite(dt)||dt<0||dt>.25)return false;
 try{return carry_passengers(stage,dt);}catch(...){return false;}
 }
private:
 // All or nothing: when a passenger cannot be moved, the lifts go back to where
 // they were and passengers already moved are put back, so a failed step leaves
 // no player standing a frame behind (or inside) the lift they ride.
 bool carry_passengers(InteractiveStage& stage,double dt){
 struct Move{std::uint64_t character_id;double x,y,platform_x,platform_y;};std::vector<Move> moves;
 for(const auto& passenger:platform_passengers_){
 const auto* platform=stage.find(passenger.platform_id);if(!platform||!active_collision(*platform)||platform->kind!=ObjectKind::Platform||!platform->visual.bounds.has_area())return false;
 PhysicsBodyState state;if(!read_character(passenger.character_id,state))return false;
 moves.push_back({passenger.character_id,state.x,state.y,platform->visual.bounds.x,platform->visual.bounds.y});
 }
 std::vector<PlatformRise> rises;
 for(const auto& o:stage.objects())if(o.enabled&&o.kind==ObjectKind::Platform&&o.speed>0)rises.push_back({o.visual.id,o.visual.bounds.y,0});
 if(moves.empty()){
 if(!stage.advance_platforms(dt))return false;
 }else{
 InteractiveStage before=stage;std::size_t moved=0;bool ok=false;
 try{
 if(stage.advance_platforms(dt)){
 ok=true;
 for(std::size_t i=0;i<moves.size()&&ok;++i){
 const auto& m=moves[i];const auto* platform=stage.find(platform_passengers_[i].platform_id);
 if(!platform||!active_collision(*platform)||!platform->visual.bounds.has_area()){ok=false;break;}
 const double x=m.x+platform->visual.bounds.x-m.platform_x,y=m.y+platform->visual.bounds.y-m.platform_y;
 ok=std::isfinite(x)&&std::isfinite(y)&&callbacks_.set_position(m.character_id,x,y);
 if(ok)++moved;
 }
 }
 }catch(...){ok=false;}
 if(!ok){
 stage=std::move(before);
 for(std::size_t i=0;i<moved;++i)try{callbacks_.set_position(moves[i].character_id,moves[i].x,moves[i].y);}catch(...){}
 return false;
 }
 }
 for(auto& r:rises)if(const auto* platform=stage.find(r.id)){r.rise=(std::max)(0.0,r.top-platform->visual.bounds.y);r.top=platform->visual.bounds.y;}
 platform_rises_=std::move(rises);platform_rises_fresh_=true;
 return true;
 }
public:
 bool set_character_velocity(std::uint64_t id,double vx,double vy){
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),id)==character_body_ids_.end())return false;return set_velocity(id,vx,vy);
 }
 bool set_character_position(std::uint64_t id,double x,double y){if(!callbacks_.set_position||std::find(character_body_ids_.begin(),character_body_ids_.end(),id)==character_body_ids_.end()||!std::isfinite(x)||!std::isfinite(y))return false;try{return callbacks_.set_position(id,x,y);}catch(...){return false;}}
 bool read_character(std::uint64_t id,PhysicsBodyState& state)const{
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),id)==character_body_ids_.end())return false;return read(id,state);
 }
 // Query contacts after the selected physics provider has stepped. Character
 // bounds are supplied by the game character controller in stage coordinates.
 bool query_character_contacts(const InteractiveStage& stage,std::uint64_t character_id,const scene2d::Bounds& bounds,double dt,CharacterContact& result)const{
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),character_id)==character_body_ids_.end()||!bounds.has_area()||!std::isfinite(dt)||dt<0||dt>.25)return false;
 CharacterContact next;next.object_id=character_id;
 for(const auto& o:stage.objects()){
 if(!active_collision(o))continue;
 // Invalid enabled colliders indicate malformed geometry; fail closed
 // without publishing a partial contact report. Valid collapsed ones are empty.
 if(!o.visual.bounds.valid())return false;
 if(!o.visual.bounds.intersects(bounds))continue;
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
 if(std::find(character_body_ids_.begin(),character_body_ids_.end(),character_id)==character_body_ids_.end()||!previous.has_area()||!desired.has_area()||!std::isfinite(dt)||dt<0||dt>.25)return false;
 CharacterResolution next;next.bounds=desired;
 const double dx=desired.x-previous.x,dy=desired.y-previous.y;
 if(!std::isfinite(dx)||!std::isfinite(dy))return false;
 // Resolve horizontal movement in the direction of travel first. This avoids
 // choosing the wrong side of a thin wall when the body has crossed it.
 // Edges are compared with a tolerance of a few rounding steps: a body put
 // against a block (b.y - height) can end one rounding step inside it, and
 // judged exactly it would then count as already inside and fall through the
 // floor on the next step, or catch on the seam between two touching tiles.
 for(const auto& o:stage.objects()){
  // Check every active collider during the first pass, including one-way
  // platforms and hazards. Invalid endpoints must not silently erase geometry.
  if(!active_collision(o))continue;
  if(!o.visual.bounds.valid())return false;
  const auto& b=o.visual.bounds;
  // Use the previous height: something the body only reaches by moving vertically
  // is a floor or ceiling for the second pass, not a wall. Cull on the other
  // axis before area/door checks; a distant door needs no lookup.
  const bool vertical_overlap=before(previous.y,b.y+b.height)&&before(b.y,previous.y+previous.height);
  if(!vertical_overlap||!blocks(stage,o))continue;
  if(dx>0&&!before(b.x,previous.x+previous.width)&&next.bounds.x+next.bounds.width>b.x){
   next.bounds.x=flush_before(b.x,next.bounds.width);next.hit_right=true;
  }else if(dx<0&&!before(previous.x,b.x+b.width)&&next.bounds.x<b.x+b.width){
   next.bounds.x=b.x+b.width;next.hit_left=true;
  }else if(overlapping(next.bounds,b)&&!overlapping(previous,b)){
   const double left=next.bounds.x+next.bounds.width-b.x;
   const double right=b.x+b.width-next.bounds.x;
   if(left<=right){next.bounds.x=flush_before(b.x,next.bounds.width);next.hit_right=true;}
   else{next.bounds.x=b.x+b.width;next.hit_left=true;}
  }
 }
 if(!next.bounds.has_area())return false;
 // Vertical sweep uses the horizontally corrected bounds, so corners slide
 // along walls and ceilings rather than tunnelling through them.
 for(const auto& o:stage.objects()){
  if(!active_collision(o))continue;
  const auto& b=o.visual.bounds;
  const bool horizontal=before(next.bounds.x,b.x+b.width)&&before(b.x,next.bounds.x+next.bounds.width);
  if(!horizontal||!blocks(stage,o))continue;
  if(dy>0&&!before(b.y,previous.y+previous.height)&&next.bounds.y+next.bounds.height>b.y){
   next.bounds.y=flush_before(b.y,next.bounds.height);next.grounded=true;
  }else if(dy<0&&!before(previous.y,b.y+b.height)&&next.bounds.y<b.y+b.height){
   next.bounds.y=b.y+b.height;next.hit_ceiling=true;
  }else if(overlapping(next.bounds,b)&&!overlapping(previous,b)){
   const double up=next.bounds.y+next.bounds.height-b.y;
   const double down=b.y+b.height-next.bounds.y;
   if(up<=down){next.bounds.y=flush_before(b.y,next.bounds.height);next.grounded=true;}
   else{next.bounds.y=b.y+b.height;next.hit_ceiling=true;}
  }
 }
 if(!next.bounds.has_area())return false;
 // One-way platforms last, so a lift cannot undo a ceiling found above.
 for(const auto& o:stage.objects()){
  if(!active_collision(o)||o.kind!=ObjectKind::Platform)continue;
  const auto& b=o.visual.bounds;
  const bool horizontal=next.bounds.x<b.x+b.width&&b.x<next.bounds.x+next.bounds.width;
  // Only a body moving down (or level) can land, judged against the platform:
  // one that went up this step also catches a body it has just passed. The
  // tolerance scales with the body so small-unit levels do not snap a body up
  // from well below the surface.
  const double rise=platform_rise(o),tolerance=(std::min)(1.0,previous.height*.05);
  const bool crossed=dy+rise>=0&&previous.y+previous.height<=b.y+rise+tolerance&&next.bounds.y+next.bounds.height>=b.y;
  if(!horizontal||!crossed||next.bounds.y+next.bounds.height<=b.y||!b.has_area())continue;
  auto landed=next.bounds;landed.y=b.y-landed.height;
  if(!landed.has_area())return false;
  // Something solid overhead holds the body, and the platform goes on without
  // it. A fit that is only tight by rounding still counts as room. Checked
  // whenever landing lifts the body, not only on a rising lift: the landing
  // tolerance alone also lifts it, and under a ceiling that pushed a body
  // resting just inside a stopped lift up into the ceiling.
  bool held=false;
  if(landed.y<next.bounds.y)for(const auto& s:stage.objects()){
   const auto& box=s.visual.bounds;const double underside=box.y+box.height;
   if(!active_collision(s)||landed.x>=box.x+box.width||box.x>=landed.x+landed.width||previous.y<underside||landed.y>=underside||!blocks(stage,s))continue;
   if(landed.y<underside-1e-6){held=true;break;}
   landed.y=underside;
  }
  if(held)continue;
  if(!landed.has_area())return false;
  next.bounds=landed;next.grounded=true;next.support_platform=o.visual.id;
 }
 for(const auto& o:stage.objects())if(o.enabled&&!o.carrier&&o.kind==ObjectKind::Hazard&&o.visual.collidable&&o.visual.bounds.intersects(next.bounds)){
  const double damage=stage.hazard_damage(o.visual.id,next.bounds,dt);
  if(damage>0){next.hazards.push_back(o.visual.id);next.hazard_damage+=damage;}
 }
 result=std::move(next);return true;
 }
 // Dynamic pickup synchronization. Callbacks must be backed by the selected
 // engine runtime; this adapter does not emulate or implement MTBX itself.
 // A pickup whose id is a registered character's body is left out: it stays
 // where the stage has it. Before, adding it was refused every frame, so no
 // pickup on the stage moved again, and had a provider taken it, collecting
 // it would have removed the character's body.
 // A removal the provider refuses because the body is already gone (it can
 // no longer be read) is let go; before, every later sync failed on it.
 bool sync_stage(InteractiveStage& stage){
 if(provider_==PhysicsProvider::None)return false;
 std::vector<std::uint64_t> current;
 try{
 for(const auto& o:stage.objects()){
 if(!simulated_pickup(o))continue;
 current.push_back(o.visual.id);
 const auto id=o.visual.id;
 const auto& bounds=o.visual.bounds;
 auto body=stage_body(id);
 if(body!=stage_bodies_.end()){
  // A pickup can be carried and released between two syncs. Its ID
  // survives, but integrating from its old position creates a false hit.
  if(body->needs_pose||body->x!=bounds.x||body->y!=bounds.y){
   if(callbacks_.set_position){
    if(!callbacks_.set_position(id,bounds.x,bounds.y))return false;
    body->x=bounds.x;body->y=bounds.y;body->needs_pose=false;
   }else{
    // Providers without teleport support need a new pickup body. Forget
    // the old registration only after removal so a failed add can retry.
    if(!callbacks_.remove_body(id))return false;
    stage_bodies_.erase(body);
    body=stage_bodies_.end();
   }
  }
 }
 if(body==stage_bodies_.end()){
  // Allocate the tracking entry before registering a provider body.
  stage_bodies_.push_back({id,bounds.x,bounds.y});
  if(!add_body({id,bounds.x,bounds.y,o.vx,o.vy})){
   stage_bodies_.pop_back();
   return false;
  }
 }else if(!set_velocity(id,o.vx,o.vy))return false;
 }
 for(auto i=stage_bodies_.begin();i!=stage_bodies_.end();){
 if(std::find(current.begin(),current.end(),i->id)==current.end()){
 if(!callbacks_.remove_body(i->id)&&body_exists(i->id))return false;
 i=stage_bodies_.erase(i);
 }else ++i;
 }
 return true;
 }catch(...){return false;}
 }
 private:
 // The provider still holds this body. A read that throws counts as held.
 bool body_exists(std::uint64_t id)const{try{PhysicsBodyState b;return callbacks_.read_body(id,b);}catch(...){return true;}}
 public:
 bool advance_stage(InteractiveStage& stage,double dt){
  if(!std::isfinite(dt)||dt<0||dt>.25||!sync_stage(stage))return false;
  const double prior_time=accumulator_;
  const auto reject=[&](){
   // A provider can step before failing. Re-seed every pickup from the
   // last published stage before retrying, even if its ID did not change.
   accumulator_=prior_time;
   for(auto& body:stage_bodies_)body.needs_pose=true;
   return false;
  };
  if(!advance(dt))return reject();

  // Stage all readbacks in existing registrations. Until all are valid,
  // preserve both live positions and the previous sweep on the stage.
  for(const auto& o:stage.objects()){
   if(!simulated_pickup(o))continue;
   auto body=stage_body(o.visual.id);
   PhysicsBodyState state;
   if(body==stage_bodies_.end()||!read(o.visual.id,state)||
      !InteractiveStage::valid_motion(state.vx,state.vy))return reject();
   auto bounds=o.visual.bounds;
   bounds.x=state.x;bounds.y=state.y;
   if(!bounds.valid())return reject();
   body->x=state.x;body->y=state.y;
   body->vx=state.vx;body->vy=state.vy;
  }

  // No provider callbacks occur during publication. Each ID and both
  // setter preconditions were checked above under exclusive stage access.
  stage.snapshot_motion();
  for(const auto& body:stage_bodies_){
   if(!stage.move(body.id,body.x,body.y)||
      !stage.set_motion(body.id,body.vx,body.vy))return reject();
  }
  stage.resolve_projectile_impacts();
  return true;
 }
 void reset(){if(provider_!=PhysicsProvider::None&&callbacks_.clear)try{callbacks_.clear();}catch(...){}provider_=PhysicsProvider::None;callbacks_={};stage_bodies_.clear();character_body_ids_.clear();platform_passengers_.clear();platform_rises_.clear();platform_rises_fresh_=false;accumulator_=0;}
};
}
