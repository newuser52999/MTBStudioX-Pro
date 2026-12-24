#pragma once
// Hit knockback for the fighting preview, on the shared MTBX physics bridge.
// A fighter who takes a hit slides away from the attacker; friction slows the
// slide and the arena's edges stop it. Walking stays with move_fighters (no
// passing the other fighter); this only adds the slide on top, through
// FightingPhysicsRuntime. MatchRuntime still decides hits, health and rounds.
#include "fighting_physics_runtime.hpp"
#include "stage_physics_basic.hpp"
#include "stage_objects.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace mtb::fighting {

class FightingKnockback {
 mtb::stage::BasicPhysics basic_;
 mtb::stage::PhysicsBridge physics_;
 FightingPhysicsRuntime bodies_;
 mtb::stage::InteractiveStage arena_;
 std::array<double,2> speed_{{0,0}};
 std::array<scene2d::Bounds,2> at_{};   // where the host last put each fighter
 double width_=0;
 bool ready_=false;
public:
 static constexpr double default_speed=320;  // arena units a second, at the hit
 static constexpr double friction=7;         // the slide dies away within a third of a second
 static constexpr double rest=5;              // below this the fighter stops
 FightingKnockback()=default;
 FightingKnockback(const FightingKnockback&)=delete;           // the bridge calls into basic_
 FightingKnockback& operator=(const FightingKnockback&)=delete;

 // Starts a round: both fighters at `p`, in an arena `arena_width` wide.
 bool reset(const std::array<scene2d::Bounds,2>& p,double arena_width){
  ready_=false;physics_.reset();bodies_=FightingPhysicsRuntime{};arena_=mtb::stage::InteractiveStage{};speed_={{0,0}};
  if(!std::isfinite(arena_width)||arena_width<=0||arena_width>100000)return false;
  if(!physics_.select(mtb::stage::PhysicsProvider::External,basic_.callbacks()))return false;
  // Walls just outside each edge, far taller than any fighter.
  mtb::stage::InteractiveObject wall;wall.kind=mtb::stage::ObjectKind::Static;
  wall.visual.id=1;wall.visual.bounds={-1000,-100000,1000,200000};
  if(!arena_.add(wall))return false;
  wall.visual.id=2;wall.visual.bounds={arena_width,-100000,1000,200000};
  if(!arena_.add(wall))return false;
  for(unsigned team=1;team<=2;++team)if(!bodies_.attach(physics_,team,100+team,p[team-1]))return false;
  at_=p;width_=arena_width;ready_=true;return true;
 }
 bool ready()const{return ready_;}
 // `team` was hit by a fighter standing at `attacker_x`: it slides away.
 bool hit(unsigned team,double attacker_x,double speed=default_speed){
  if(!ready_||team<1||team>2||!std::isfinite(attacker_x)||!std::isfinite(speed)||speed<0||speed>10000)return false;
  // Judge the side from where the fighter stands now. The physics body only
  // follows the fighter while something slides, so after walking it can be
  // far behind: a fighter who walked past their round-start spot slid toward
  // the attacker instead of away.
  const auto& b=at_[team-1];
  const double centre=b.x+b.width*.5;
  const double away=centre>=attacker_x?1:-1;
  speed_[team-1]=away*speed;
  return bodies_.apply_hit_reaction(physics_,team,speed_[team-1],0);
 }
 double slide_speed(unsigned team)const{return team>=1&&team<=2?speed_[team-1]:0;}
 bool sliding()const{return speed_[0]!=0||speed_[1]!=0;}
 // One step after walking: `p` holds where walking put the fighters and gets
 // the slide added. Fighters keep their walking y. Returns false on bad input
 // or a physics failure, leaving `p` as walking left it.
 bool step(std::array<scene2d::Bounds,2>& p,double dt){
  if(!ready_||!std::isfinite(dt)||dt<0||dt>.25)return false;
  if(!sliding()){                            // nothing to do: walking alone
   for(unsigned i=0;i<2;++i)if(p[i].valid()&&p[i].width>0&&p[i].height>0)at_[i]=p[i];
   return true;
  }
  for(unsigned team=1;team<=2;++team){
   const auto& b=p[team-1];
   if(!b.valid()||b.width<=0||b.height<=0||b.width>width_)return false;
   if(!bodies_.apply_hit_reaction(physics_,team,speed_[team-1],0)||!bodies_.place(physics_,team,b))return false;
   // The slide for exactly this frame. The bridge's world step runs on a fixed
   // 1/60 s clock, so at the preview's 100 Hz it moved the body on three
   // frames in five and not at all on the others: the slide juddered, and a
   // fighter could jump two thirds of a frame further than its speed allows.
   // Moving the body here keeps the slide smooth at any frame time; the
   // bridge still resolves it against the arena walls below.
   if(!physics_.set_character_position(bodies_.fighter(team)->object_id,b.x+speed_[team-1]*dt,b.y))return false;
  }
  auto next=p;
  for(unsigned team=1;team<=2;++team){
   if(!bodies_.resolve_after_world_step(physics_,arena_,team,dt))return false;
   const auto* body=bodies_.fighter(team);
   next[team-1].x=std::clamp(body->bounds.x,0.0,width_-p[team-1].width);
   double v=body->vx*std::exp(-friction*dt);  // a wall already zeroed it
   if(std::abs(v)<rest)v=0;
   speed_[team-1]=v;
  }
  // The slide never pushes one fighter through the other: whoever slid into
  // the other stops at contact and loses the rest of the slide.
  const unsigned l=p[0].x<=p[1].x?0:1,r=1-l;
  if(next[r].x-next[l].x<p[l].width){
   if(next[l].x!=p[l].x){next[l].x=std::min(next[l].x,next[r].x-p[l].width);speed_[l]=0;}
   if(next[r].x-next[l].x<p[l].width&&next[r].x!=p[r].x){next[r].x=next[l].x+p[l].width;speed_[r]=0;}
   if(next[r].x-next[l].x<p[l].width){next[l].x=p[l].x;next[r].x=p[r].x;speed_={{0,0}};}
  }
  p=next;at_=p;return true;
 }
};

} // namespace mtb::fighting
