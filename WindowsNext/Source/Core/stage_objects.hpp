#pragma once
#include "scene2d.hpp"
#include "frame_countdown.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>
namespace mtb::stage {
enum class ObjectKind {Static,Pickup,Destructible,Platform,Door,Hazard};
struct InteractiveObject {
 scene2d::Object visual;
 ObjectKind kind=ObjectKind::Static;
 unsigned health=100;
 bool enabled=true;
 std::uint64_t carrier=0;
 double vx=0,vy=0,previous_x=0,previous_y=0;unsigned impact_damage=25;
 double start_x=0,start_y=0,end_x=0,end_y=0,speed=0,progress=0;bool returning=false;
 bool locked=false,open=false;std::uint64_t required_key=0;double door_progress=0,door_speed=2;
 double damage_per_second=0,active_period=0,inactive_period=0,phase=0;bool hazard_enabled=true;
};
class InteractiveStage {
 std::vector<InteractiveObject> objects_;
 // A stopped projectile must not reuse its previous swept path. The same
 // eligibility rules apply to direct, swept and automatic damage.
 static bool can_impact(const InteractiveObject* p,const InteractiveObject* t,unsigned amount){
  return p&&t&&amount&&p->enabled&&!p->carrier&&p->kind==ObjectKind::Pickup&&p->visual.collidable&&
   (p->vx!=0||p->vy!=0)&&t->enabled&&t->health&&t->kind==ObjectKind::Destructible&&t->visual.collidable;
 }
public:
 const InteractiveObject* find(std::uint64_t id)const{for(const auto& o:objects_)if(o.visual.id==id)return &o;return nullptr;}
 bool add(const InteractiveObject& o){
 if(o.carrier||!std::isfinite(o.vx)||!std::isfinite(o.vy)||objects_.size()>=4096||find(o.visual.id)||!o.health||static_cast<unsigned>(o.kind)>static_cast<unsigned>(ObjectKind::Hazard))return false;
 scene2d::Scene validation;if(!validation.add(o.visual)||o.visual.bounds.width<=0||o.visual.bounds.height<=0)return false;
 objects_.push_back(o);return true;
 }
 bool remove(std::uint64_t id){auto i=std::find_if(objects_.begin(),objects_.end(),[id](const auto& o){return o.visual.id==id;});if(i==objects_.end())return false;objects_.erase(i);return true;}
 bool set_enabled(std::uint64_t id,bool enabled){for(auto& o:objects_)if(o.visual.id==id){if(enabled&&!o.health)return false;o.enabled=enabled;return true;}return false;}
 bool move(std::uint64_t id,double x,double y){if(!std::isfinite(x)||!std::isfinite(y))return false;for(auto& o:objects_)if(o.visual.id==id){auto bounds=o.visual.bounds;bounds.x=x;bounds.y=y;if(!bounds.valid())return false;o.visual.bounds=bounds;return true;}return false;}
 scene2d::Scene scene()const{scene2d::Scene result;for(const auto& o:objects_)if(o.enabled&&!o.carrier)result.add(o.visual);return result;}
 std::vector<std::uint64_t> query(const scene2d::Bounds& bounds,ObjectKind kind)const{std::vector<std::uint64_t> result;for(const auto& o:objects_)if(o.enabled&&!o.carrier&&o.kind==kind&&o.visual.bounds.intersects(bounds))result.push_back(o.visual.id);return result;}
 bool pickup(std::uint64_t id,std::uint64_t actor,const scene2d::Bounds& reach){
 if(!actor)return false;for(const auto& o:objects_)if(o.carrier==actor)return false;
 for(auto& o:objects_)if(o.visual.id==id&&o.enabled&&!o.carrier&&o.kind==ObjectKind::Pickup&&o.visual.bounds.intersects(reach)){o.carrier=actor;o.vx=o.vy=0;return true;}return false;
 }
 bool release(std::uint64_t actor,double x,double y,double vx=0,double vy=0){
 if(!actor||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(vx)||!std::isfinite(vy)||std::abs(vx)>10000||std::abs(vy)>10000)return false;
 for(auto& o:objects_)if(o.carrier==actor){auto bounds=o.visual.bounds;bounds.x=x;bounds.y=y;if(!bounds.valid())return false;o.carrier=0;o.visual.bounds=bounds;
 // Carrying is not flight. Begin the sweep at the release location.
 o.previous_x=x;o.previous_y=y;o.vx=vx;o.vy=vy;return true;}return false;
 }
 static bool valid_motion(double vx,double vy)noexcept{
  return std::isfinite(vx)&&std::isfinite(vy)&&std::abs(vx)<=10000&&std::abs(vy)<=10000;
 }
 bool set_motion(std::uint64_t id,double vx,double vy){
 if(!valid_motion(vx,vy))return false;
 for(auto& o:objects_)if(o.visual.id==id){o.vx=vx;o.vy=vy;return true;}return false;
 }
 bool snapshot_motion(){for(auto& o:objects_){o.previous_x=o.visual.bounds.x;o.previous_y=o.visual.bounds.y;}return true;}
 bool advance_pickups(double dt){
 if(!std::isfinite(dt)||dt<0||dt>0.25)return false;
 for(const auto& o:objects_)if(o.enabled&&!o.carrier&&o.kind==ObjectKind::Pickup)if(!std::isfinite(o.visual.bounds.x+o.vx*dt)||!std::isfinite(o.visual.bounds.y+o.vy*dt))return false;
 for(auto& o:objects_)if(o.enabled&&!o.carrier&&o.kind==ObjectKind::Pickup){o.visual.bounds.x+=o.vx*dt;o.visual.bounds.y+=o.vy*dt;}return true;
 }
 bool damage(std::uint64_t id,unsigned amount,bool& destroyed){
 destroyed=false;if(!amount)return false;
 for(auto& o:objects_)if(o.visual.id==id&&o.enabled&&o.health&&o.kind==ObjectKind::Destructible){
 if(amount>=o.health){o.health=0;o.enabled=false;destroyed=true;}else o.health-=amount;return true;
 }return false;
 }
 bool set_impact_damage(std::uint64_t id,unsigned damage){if(!damage||damage>100000)return false;for(auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Pickup){o.impact_damage=damage;return true;}return false;}
private:
 static bool sweep_geometry(const InteractiveObject& p){
  const auto& end=p.visual.bounds;
  const scene2d::Bounds start{p.previous_x,p.previous_y,end.width,end.height};
  return start.has_area()&&end.has_area();
 }
 // When during this frame's move (previous position to current) projectile p
 // first overlaps t, as a fraction 0..1 of the move. Touching an edge or a
 // corner is not overlapping, as in Bounds::intersects, so a pickup sliding
 // along the top of a crate does not hit it.
 static bool sweep_entry_checked_geometry(const InteractiveObject& p,const InteractiveObject& t,double& when){
 const double dx=p.visual.bounds.x-p.previous_x,dy=p.visual.bounds.y-p.previous_y;
 if(!std::isfinite(dx)||!std::isfinite(dy))return false;
 const double minx=t.visual.bounds.x-p.visual.bounds.width,maxx=t.visual.bounds.x+t.visual.bounds.width;
 const double miny=t.visual.bounds.y-p.visual.bounds.height,maxy=t.visual.bounds.y+t.visual.bounds.height;
 double enter=0,leave=1;
 auto slab=[&](double origin,double delta,double lo,double hi){if(delta==0)return origin>lo&&origin<hi;double a=(lo-origin)/delta,b=(hi-origin)/delta;if(a>b)std::swap(a,b);enter=(std::max)(enter,a);leave=(std::min)(leave,b);return enter<leave;};
 if(!slab(p.previous_x,dx,minx,maxx)||!slab(p.previous_y,dy,miny,maxy)||leave<=0||enter>=1)return false;
 when=enter;return true;
 }
public:
 static bool sweep_entry(const InteractiveObject& p,const InteractiveObject& t,double& when){
  return t.visual.bounds.has_area()&&sweep_geometry(p)&&sweep_entry_checked_geometry(p,t,when);
 }
 bool moved_this_frame(const InteractiveObject& p)const{return p.previous_x!=p.visual.bounds.x||p.previous_y!=p.visual.bounds.y;}
 bool swept_impact(std::uint64_t projectile,std::uint64_t target,unsigned amount,bool& destroyed){
 destroyed=false;auto* p=[&]()->InteractiveObject*{for(auto& o:objects_)if(o.visual.id==projectile)return &o;return nullptr;}();const auto* t=find(target);
 if(!can_impact(p,t,amount))return false;
 if(!moved_this_frame(*p))return impact(projectile,target,amount,destroyed);
 double when=0;if(!sweep_entry(*p,*t,when))return false;
 if(!damage(target,amount,destroyed))return false;p->vx=p->vy=0;return true;
 }
 bool impact(std::uint64_t projectile,std::uint64_t target,unsigned amount,bool& destroyed){
 destroyed=false;const auto* p=find(projectile);const auto* t=find(target);
 if(!can_impact(p,t,amount)||!p->visual.bounds.intersects(t->visual.bounds))return false;
 if(!damage(target,amount,destroyed))return false;
 for(auto& o:objects_)if(o.visual.id==projectile){o.vx=o.vy=0;break;}return true;
 }
 unsigned resolve_projectile_impacts(){
 // This operation changes health/enabled/velocity only; objects_ is never
 // resized or reordered. Store indices in insertion order to avoid an ID
 // lookup through the entire stage for every candidate pair.
 std::vector<std::size_t> projectiles,targets;
 for(std::size_t i=0;i<objects_.size();++i){
  const auto& o=objects_[i];
  // Check represented area once per object, outside the pair loop.
  if(o.enabled&&!o.carrier&&o.kind==ObjectKind::Pickup&&o.visual.collidable&&
     (o.vx!=0||o.vy!=0)&&sweep_geometry(o))projectiles.push_back(i);
  if(o.enabled&&o.kind==ObjectKind::Destructible&&o.visual.collidable&&o.visual.bounds.has_area())targets.push_back(i);
 }
 // Each moving projectile hits the target its path reaches first, not the
 // first one in the object list: a crate thrown past a near box into a far
 // one breaks the near box. Equal times keep list order.
 unsigned hits=0;
 for(auto projectile:projectiles){
  const auto* p=&objects_[projectile];if(p->vx==0&&p->vy==0)continue;
  std::uint64_t best=0;double best_when=2;
  for(auto target:targets){
   const auto* t=&objects_[target];if(!t->enabled||!t->health)continue;
   double when=2;
   if(moved_this_frame(*p)){if(!sweep_entry_checked_geometry(*p,*t,when))continue;}
   else if(p->visual.bounds.intersects(t->visual.bounds))when=0;else continue;
   if(when<best_when){best_when=when;best=t->visual.id;}
  }
  bool destroyed=false;
  if(best&&swept_impact(p->visual.id,best,p->impact_damage,destroyed))++hits;
 }
 return hits;
 }
 bool configure_platform(std::uint64_t id,double sx,double sy,double ex,double ey,double speed,bool returning){
 if(!std::isfinite(sx)||!std::isfinite(sy)||!std::isfinite(ex)||!std::isfinite(ey)||!std::isfinite(speed)||speed<=0||speed>10000)return false;
 for(auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Platform){o.start_x=sx;o.start_y=sy;o.end_x=ex;o.end_y=ey;o.speed=speed;o.progress=0;o.returning=returning;o.visual.bounds.x=sx;o.visual.bounds.y=sy;return true;}return false;
 }
 // Puts a moving platform back to where `saved`, an earlier copy of it, was.
 bool reset_platform(const InteractiveObject& saved){
 if(saved.kind!=ObjectKind::Platform||!std::isfinite(saved.progress)||saved.progress<0||saved.progress>2)return false;
 for(auto& o:objects_)if(o.visual.id==saved.visual.id&&o.kind==ObjectKind::Platform)return move(saved.visual.id,saved.visual.bounds.x,saved.visual.bounds.y)&&((o.progress=saved.progress),true);
 return false;
 }
 // A lift's progress grows by speed*dt/length a frame, so it carries the
 // rounding residue of the other gameplay timers (frame_countdown.hpp): a
 // one-way lift reached its end a frame late, and a lift that goes back and
 // forth turned a hair short of its end or start. Within a microsecond of
 // travel of an end counts as there, and the lift snaps to it exactly.
 static double platform_step(double progress,double delta,double tolerance,bool returning){
  double next=progress+delta;
  if(!returning)return next>=1-tolerance?1.0:next;
  if(next>=2-tolerance){next=std::fmod(next,2.0);if(next<=tolerance||next>=2-tolerance)next=0;}
  return std::fabs(next-1)<=tolerance?1.0:next;
 }
 bool advance_platforms(double dt){
 if(!std::isfinite(dt)||dt<0||dt>.25)return false;
 for(const auto& o:objects_)if(o.enabled&&o.kind==ObjectKind::Platform&&o.speed>0){double length=std::hypot(o.end_x-o.start_x,o.end_y-o.start_y);if(!std::isfinite(length))return false;}
 for(auto& o:objects_)if(o.enabled&&o.kind==ObjectKind::Platform&&o.speed>0){double length=std::hypot(o.end_x-o.start_x,o.end_y-o.start_y);if(length<=0)continue;/* nowhere to go: it stays put */double delta=o.speed*dt/length;if(!std::isfinite(delta))continue;/* a path too short to measure at this speed: it stays put too, instead of fmod(inf,2) making it NaN */
 const double tolerance=o.speed*mtb::gameplay::timer_finished_below/length;o.progress=platform_step(o.progress,delta,std::isfinite(tolerance)?tolerance:0.0,o.returning);
 const double t=o.returning&&o.progress>1?2-o.progress:o.progress;o.visual.bounds.x=t==1?o.end_x:o.start_x+(o.end_x-o.start_x)*t;o.visual.bounds.y=t==1?o.end_y:o.start_y+(o.end_y-o.start_y)*t;}
 return true;
 }
 bool configure_door(std::uint64_t id,bool locked,std::uint64_t key,double speed=2){
 if(!std::isfinite(speed)||speed<=0||speed>10||(locked&&!key))return false;
 for(auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Door){o.locked=locked;o.required_key=locked?key:0;o.door_speed=speed;o.open=false;o.door_progress=0;return true;}return false;
 }
 bool unlock_door(std::uint64_t id,std::uint64_t key){
 for(auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Door&&o.locked&&o.required_key==key){o.locked=false;o.required_key=0;return true;}return false;
 }
 bool set_door_open(std::uint64_t id,bool open){
 for(auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Door&&!o.locked){o.open=open;return true;}return false;
 }
 // A door's progress grows by speed*dt a frame, so it carries the rounding
 // residue of the other gameplay timers (frame_countdown.hpp): at 24 Hz and
 // 1 a second it let the player through a frame late. Within a microsecond
 // of travel (speed times 1e-6 s) of a mark counts as reached, and the door
 // snaps to fully open or shut.
 static bool door_reached(double progress,double mark,double speed){return progress>=mark-speed*mtb::gameplay::timer_finished_below;}
 bool advance_doors(double dt){
 if(!std::isfinite(dt)||dt<0||dt>.25)return false;
 for(auto& o:objects_)if(o.enabled&&o.kind==ObjectKind::Door){const double step=o.door_speed*dt;
  if(o.open){const double next=o.door_progress+step;o.door_progress=door_reached(next,1.0,o.door_speed)?1.0:next;}
  else{const double next=o.door_progress-step;o.door_progress=next<=o.door_speed*mtb::gameplay::timer_finished_below?0.0:next;}}
 return true;
 }
 bool door_passable(std::uint64_t id)const{for(const auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Door)return o.enabled&&!o.locked&&door_reached(o.door_progress,.95,o.door_speed);return false;}
 bool configure_hazard(std::uint64_t id,double damage,double active,double inactive,double phase=0){
 if(!std::isfinite(damage)||damage<0||damage>100000||!std::isfinite(active)||active<0||active>3600||!std::isfinite(inactive)||inactive<0||inactive>3600||!std::isfinite(phase)||phase<0||phase>3600||((active==0)!=(inactive==0)))return false;
 for(auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Hazard){o.damage_per_second=damage;o.active_period=active;o.inactive_period=inactive;o.phase=phase;o.hazard_enabled=true;return true;}return false;
 }
 bool set_hazard_enabled(std::uint64_t id,bool enabled){for(auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Hazard){o.hazard_enabled=enabled;return true;}return false;}
 // Where a switching hazard is in its on/off cycle, from 0 up to the cycle's
 // length. Within a microsecond of a boundary is the boundary, as for every
 // other gameplay timer (frame_countdown.hpp): phase grows by dt each frame,
 // and the rounding residue of that sum turned a hazard off one frame early
 // or late. A 0.25 s spike at 30 Hz was on 7 frames each cycle, not 8; at
 // 60 Hz a 0.5 s one stayed on 31 frames the first time.
 static double hazard_cycle_phase(double phase,double cycle){
  if(mtb::gameplay::reached(phase,cycle))phase=std::fmod(phase,cycle);
  return mtb::gameplay::reached(phase,cycle)||phase<0?0.0:phase;
 }
 bool advance_hazards(double dt){
 if(!std::isfinite(dt)||dt<0||dt>.25)return false;
 for(auto& o:objects_)if(o.kind==ObjectKind::Hazard&&o.active_period>0){const double cycle=o.active_period+o.inactive_period;o.phase=hazard_cycle_phase(o.phase+dt,cycle);}return true;
 }
 bool hazard_active(std::uint64_t id)const{for(const auto& o:objects_)if(o.visual.id==id&&o.enabled&&o.hazard_enabled&&o.kind==ObjectKind::Hazard)return o.active_period==0||o.inactive_period==0||!mtb::gameplay::reached(hazard_cycle_phase(o.phase,o.active_period+o.inactive_period),o.active_period);return false;}
 double hazard_damage(std::uint64_t id,const scene2d::Bounds& target,double dt)const{if(!std::isfinite(dt)||dt<0||dt>.25)return 0;for(const auto& o:objects_)if(o.visual.id==id&&o.kind==ObjectKind::Hazard&&hazard_active(id)&&o.visual.bounds.intersects(target))return o.damage_per_second*dt;return 0;}
 // Takes a whole stage, as loaded from a project. Accepts only what this
 // class's own calls could have made: a damaged file with, say, a lift speed
 // of 1e300, a pickup thrown at 1e308 units/s (its next step is refused), a
 // locked door without a key (it can never open) or two objects carried by
 // one actor is refused as a whole. One exception, kept on purpose: a hazard
 // may deal any finite rate; play mode caps a hit at full health
 // (stage_play_hazard_test check 13).
 bool replace_all(const std::vector<InteractiveObject>& items){
 if(items.size()>4096)return false;InteractiveStage validated;
 auto within=[](double v,double lo,double hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
 for(const auto& o:items){auto candidate=o;candidate.carrier=0;if(!candidate.health&&!candidate.enabled&&candidate.kind==ObjectKind::Destructible)candidate.health=1;if(!validated.add(candidate)||!std::isfinite(o.previous_x)||!std::isfinite(o.previous_y)||!std::isfinite(o.start_x)||!std::isfinite(o.start_y)||!std::isfinite(o.end_x)||!std::isfinite(o.end_y)||!std::isfinite(o.speed)||o.speed<0||!std::isfinite(o.progress)||o.progress<0||o.progress>2||!std::isfinite(o.door_progress)||o.door_progress<0||o.door_progress>1||!std::isfinite(o.door_speed)||o.door_speed<=0||!std::isfinite(o.damage_per_second)||o.damage_per_second<0||!std::isfinite(o.active_period)||o.active_period<0||!std::isfinite(o.inactive_period)||o.inactive_period<0||!std::isfinite(o.phase)||o.phase<0)return false;
  // The limits release/set_motion, set_impact_damage, configure_platform,
  // configure_door and configure_hazard (except its damage) enforce. A hazard's phase may reach
  // one whole cycle (advance_hazards keeps it below active+inactive).
  if(!within(o.vx,-10000,10000)||!within(o.vy,-10000,10000)||!o.impact_damage||o.impact_damage>100000||
     o.speed>10000||o.door_speed>10||(o.locked&&!o.required_key)||
     o.active_period>3600||o.inactive_period>3600||
     (o.active_period==0)!=(o.inactive_period==0)||o.phase>7200)return false;
  if(o.carrier)for(const auto& other:items)if(&other!=&o&&other.carrier==o.carrier)return false;
 }
 objects_=items;return true;
 }
 const std::vector<InteractiveObject>& objects()const{return objects_;}
 std::size_t size()const{return objects_.size();}
};
}
