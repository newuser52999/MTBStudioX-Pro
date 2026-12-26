// Fuzz of a lift carrying the player into something solid, at fractional
// coordinates and speeds, as stages are built freely in the editor. The soak
// test has one such case written out (whole numbers, one speed); this one
// varies everything:
//  - A lift runs sideways, on a slant or up, and across its path hangs a wall,
//    a closed door or an unbroken crate, low enough to meet a rider but clear
//    of the lift itself (the lift passes under it).
//  - The player stands still, walks with the lift, walks against it or jumps.
//  - Frame times vary, and some lifts are fast (up to 1,500 units a second,
//    25 a frame, more than the player is wide).
// Every update must succeed, the player stays finite, and while the screen is
// not dark the player is never inside the obstacle or the ground (overlap
// deeper than rounding), and never passes from one side of a wall to the other
// while overlapping it vertically.
#include "../Source/Core/stage_play.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>

using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::PlayInput;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

namespace {
constexpr double pw=StagePlay::player_width,ph=StagePlay::player_height;
int failures=0;
void check(bool ok,const char* what,unsigned seed,int frame){
 if(ok)return;
 if(++failures<=10)std::fprintf(stderr,"stage_lift_obstacle_fuzz: %s (case %u, frame %d)\n",what,seed,frame);
}
InteractiveObject make(std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
 InteractiveObject o;o.visual.id=id;o.visual.bounds={x,y,w,h};o.kind=kind;
 if(kind==ObjectKind::Destructible)o.health=50;
 return o;
}
bool blocking(const InteractiveStage& stage,const InteractiveObject& o){
 if(!o.enabled||!o.visual.collidable)return false;
 if(o.kind==ObjectKind::Door)return !stage.door_passable(o.visual.id);
 return o.kind==ObjectKind::Static||o.kind==ObjectKind::Destructible;
}
// Overlap deeper than rounding: resting against a wall is touching, not inside.
bool inside(const mtb::scene2d::Bounds& a,const mtb::scene2d::Bounds& b){
 const double ox=(std::min)(a.x+a.width,b.x+b.width)-(std::max)(a.x,b.x);
 const double oy=(std::min)(a.y+a.height,b.y+b.height)-(std::max)(a.y,b.y);
 return ox>0.01&&oy>0.01;
}
const InteractiveObject* embedded(const StagePlay& play){
 const mtb::scene2d::Bounds body{play.player().x,play.player().y,pw,ph};
 for(const auto& o:play.stage().objects())
  if(blocking(play.stage(),o)&&inside(body,o.visual.bounds))return &o;
 return nullptr;
}
constexpr std::uint64_t floor_id=1,lift_id=2,obstacle_id=3,key_id=4;
}

int main(){
 std::mt19937 rng(20261219u);
 auto uni=[&](double lo,double hi){return std::uniform_real_distribution<double>(lo,hi)(rng);};
 unsigned cases=0,rode=0,stopped=0,crossed_checks=0,met=0;
 const ObjectKind kinds[]={ObjectKind::Static,ObjectKind::Door,ObjectKind::Destructible};
 for(unsigned s=0;s<1500&&failures<=10;++s){
  const ObjectKind kind=kinds[s%3];
  const unsigned path=(s/3)%3; // 0 sideways, 1 slanted, 2 straight up
  const double lw=uni(pw+2,160),lh=uni(4,20);
  const double sx=uni(60,400),sy=uni(260,420);
  const double dir=rng()%2?1.0:-1.0;
  double ex=sx,ey=sy;
  if(path==0)ex=sx+dir*uni(200,600);
  else if(path==1){ex=sx+dir*uni(200,600);ey=sy-uni(20,180);}
  else ey=sy-uni(100,220);
  const double speed=s%5==0?uni(900,1500):s%5==1?uni(5,40):uni(40,900);
  const bool returning=s%4!=0;
  const double floor_y=std::max(sy,ey)+lh+uni(60,200);
  // The obstacle meets a rider on the lift but lets the lift itself pass.
  double ox,oy,ow,oh;
  if(path==2){
   // A ceiling over the lift's whole top, below the end of its rise.
   ow=uni(lw+10,lw+200);ox=sx-uni(5,ow-lw-5);
   oh=uni(8,40);oy=ey-ph*uni(.2,.95)-oh;
  }else{
   // A wall across the path, its bottom between the lift's top and the
   // rider's head wherever the lift is at that point.
   const double t=uni(.35,.7);
   const double cx=sx+(ex-sx)*t,cy=sy+(ey-sy)*t;
   ow=uni(4,60);oh=uni(20,200);
   ox=cx+(dir>0?lw+uni(5,40):-uni(5,40)-ow);
   const double gap=uni(.5,ph-1); // how far above the lift's top the wall ends
   oy=std::min(cy,sy)-gap-oh-(path==1?std::abs(ey-sy):0)*uni(0,.4);
  }
  InteractiveStage stage;StageCheckpointSystem points;
  bool built=stage.add(make(floor_id,ObjectKind::Static,-300,floor_y,2400,40))&&
             stage.add(make(lift_id,ObjectKind::Platform,sx,sy,lw,lh))&&
             stage.configure_platform(lift_id,sx,sy,ex,ey,speed,returning)&&
             stage.add(make(obstacle_id,kind,ox,oy,ow,oh));
  if(kind==ObjectKind::Door){
   // Locked by a key far away on the floor, so it stays closed.
   built=built&&stage.add(make(key_id,ObjectKind::Pickup,1900,floor_y-20,10,10))&&
         stage.configure_door(obstacle_id,true,key_id);
  }
  const double px=sx+uni(0,lw-pw);
  StagePlay game;
  if(!built||!points.add(1,px,sy-ph)||!points.activate(1)||!game.load(stage,points)){
   check(false,"stage refused",s,0);continue;
  }
  ++cases;
  PlayInput input;
  const unsigned style=s%7; // 0..2 still, 3 with the lift, 4 against, 5 jumping, 6 random
  if(style==3)input.move=ex>=sx?1:-1;
  if(style==4)input.move=ex>=sx?-1:1;
  bool carried=false;
  const auto& wall=[&]()->const mtb::scene2d::Bounds&{return game.stage().find(obstacle_id)->visual.bounds;};
  double last_x=game.player().x,last_y=game.player().y;
  for(int f=0;f<900&&failures<=10;++f){
   if(style==5)input.jump=f%30==0;
   if(style==6&&rng()%10==0){input.move=static_cast<int>(rng()%3)-1;input.jump=rng()%3==0;}
   const double dt=rng()%25==0?uni(.001,.12):1.0/60;
   if(!game.update(dt,input)){check(false,"update failed",s,f);break;}
   const double x=game.player().x,y=game.player().y;
   if(!std::isfinite(x)||!std::isfinite(y)){check(false,"player not finite",s,f);break;}
   if(game.carrier()==lift_id)carried=true;
   if(game.fade()==0){
    if(const auto* o=embedded(game)){
     if(failures<3)std::fprintf(stderr,"  kind %d path %u speed %.6g style %u player (%.17g, %.17g) inside %llu (%.17g, %.17g, %.17g, %.17g) carrier %llu\n",
      static_cast<int>(kind),path,speed,style,x,y,static_cast<unsigned long long>(o->visual.id),
      o->visual.bounds.x,o->visual.bounds.y,o->visual.bounds.width,o->visual.bounds.height,
      static_cast<unsigned long long>(game.carrier()));
     check(false,"player inside a solid",s,f);
    }
    // Held under a ceiling: the lift rose on without the rider.
    if(path==2&&std::abs(y-wall().y-wall().height)<=.01)++met;
    // Never through a wall sideways: a body overlapping the wall's height on
    // both frames cannot swap sides of it (a respawn is a fade, not a step).
    if(game.stage().find(obstacle_id)&&blocking(game.stage(),*game.stage().find(obstacle_id))){
     const auto& b=wall();
     const bool level=last_y<b.y+b.height-.01&&b.y<last_y+ph-.01&&y<b.y+b.height-.01&&b.y<y+ph-.01;
     if(level){
      ++crossed_checks;
      if(std::abs(x+pw-b.x)<=.01||std::abs(x-b.x-b.width)<=.01)++met; // pressed against its side
      const bool was_left=last_x+pw<=b.x+.01,now_right=x>=b.x+b.width-.01;
      const bool was_right=last_x>=b.x+b.width-.01,now_left=x+pw<=b.x+.01;
      check(!(was_left&&now_right)&&!(was_right&&now_left),"player passed through a wall",s,f);
     }
    }
   }
   last_x=x;last_y=y;
  }
  rode+=carried;
  if(carried&&game.carrier()!=lift_id)++stopped;
 }
 if(failures){std::fprintf(stderr,"stage_lift_obstacle_fuzz: %d failures\n",failures);return 1;}
 if(cases<1400||rode<cases/2||!stopped||met<cases){
  std::fprintf(stderr,"stage_lift_obstacle_fuzz: too few cases exercised (%u cases, %u rode, %u left a lift, %u frames against the obstacle)\n",cases,rode,stopped,met);
  return 1;
 }
 std::printf("stage_lift_obstacle_fuzz: %u lifts into walls, doors and crates; %u ridden, %u ended off the lift, %u level frames checked, %u against the obstacle: all passed\n",
  cases,rode,stopped,crossed_checks,met);
 return 0;
}
