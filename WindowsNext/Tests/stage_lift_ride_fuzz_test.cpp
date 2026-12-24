// Fuzz of riding a lift in platformer play mode (StagePlay) at fractional
// coordinates and speeds, as lifts are placed freely in the editor. The fixed
// lift tests use whole numbers and vertical paths only.
//  - A player standing still on a lift that goes up, down, sideways or on a
//    slant, there and back or one way, stays on it every frame: grounded,
//    carried by it, feet flush with its top, and the same distance from its
//    left edge as at the start (the lift never slides out from under them).
//  - A one-way lift that has reached its end and stopped keeps the player.
//  - Nobody dies or is put back at the start point on the way.
//  - After walking off a lift with nothing below and falling out of the
//    stage, the player is put back on the lift (reset to its start) and rides
//    it again from the very next frame.
#include "../Source/Core/stage_play.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>

using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

namespace {
int failures=0;
void check(bool ok,const char* what,unsigned seed,int frame){
 if(ok)return;
 if(++failures<=10)std::fprintf(stderr,"stage_lift_ride_fuzz: %s (case %u, frame %d)\n",what,seed,frame);
}
bool piece(InteractiveStage& stage,std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
 InteractiveObject o;o.visual.id=id;o.visual.bounds={x,y,w,h};o.kind=kind;return stage.add(o);
}
constexpr std::uint64_t floor_id=1,lift_id=2;
}

int main(){
 std::mt19937 rng(20261219u);
 auto uni=[&](double lo,double hi){return std::uniform_real_distribution<double>(lo,hi)(rng);};
 const double dt=1.0/60.0;
 unsigned cases=0,frames_checked=0,stopped_frames=0;
 for(unsigned s=0;s<1200;++s){
  // Path: 0 up/down, 1 sideways, 2 slanted, 3 steep slant.
  const unsigned kind=s%4;
  const double w=uni(StagePlay::player_width+2,220),h=uni(4,24);
  const double sx=uni(20,900),sy=uni(120,700);
  const double length=uni(20,500),sign=rng()%2?1.0:-1.0;
  double ex=sx,ey=sy;
  if(kind==0)ey=sy+sign*length;
  else if(kind==1)ex=sx+sign*length;
  else{const double a=kind==2?uni(.15,.6):uni(1.0,1.45);ex=sx+(rng()%2?1:-1)*length*std::cos(a);ey=sy+sign*length*std::sin(a);}
  ey=std::clamp(ey,80.0,1100.0); // keep the whole path above the floor
  const double speed=s%5==0?uni(1000,1500):s%5==1?uni(2,20):uni(20,1000);
  const bool returning=s%3!=0;
  InteractiveStage stage;StageCheckpointSystem points;
  // A floor well below every path keeps the world tall enough to ride in.
  const bool built=piece(stage,floor_id,ObjectKind::Static,-200,1300,2400,40)&&
                   piece(stage,lift_id,ObjectKind::Platform,sx,sy,w,h)&&
                   stage.configure_platform(lift_id,sx,sy,ex,ey,speed,returning);
  // Standing anywhere on the lift, even with part of the body over its edge.
  const double px=sx+uni(-StagePlay::player_width*.4,w-StagePlay::player_width*.6);
  StagePlay game;
  if(!built||!points.add(1,px,sy-StagePlay::player_height)||!points.activate(1)||!game.load(stage,points)){
   check(false,"stage refused",s,0);continue;
  }
  auto lift=[&]{return game.stage().find(lift_id);};
  const double offset=game.player().x-lift()->visual.bounds.x;
  const double travel=std::hypot(ex-sx,ey-sy);
  const int wanted=static_cast<int>((returning?2.2:1.0)*travel/speed*60)+90;
  const int frames=std::min(4000,wanted); // very slow lifts are only ridden part of the way
  bool ended=false;
  for(int f=0;f<frames;++f){
   if(!game.update(dt,{})){check(false,"update failed",s,f);break;}
   const auto& b=lift()->visual.bounds;
   const double feet=game.player().y+StagePlay::player_height;
   const double tol=1e-9*(std::max)({1.0,std::abs(feet),std::abs(static_cast<double>(b.y))})*8;
   const bool flush=std::abs(feet-b.y)<=tol;
   const bool kept=std::abs(game.player().x-b.x-offset)<=1e-6;
   check(game.player().grounded,"player on a lift lost the ground",s,f);
   check(game.carrier()==lift_id,"lift stopped carrying the player",s,f);
   check(flush,"feet not on the lift's top",s,f);
   check(kept,"lift slid out from under the player",s,f);
   if((!flush||!kept)&&failures<=3)
    std::fprintf(stderr,"  kind %u speed %.6g w %.6g feet %.17g top %.17g dx %.17g\n",kind,speed,w,feet,b.y,game.player().x-b.x-offset);
   if(!returning&&lift()->progress>=1){ended=true;++stopped_frames;}
   ++frames_checked;
   if(failures>10)break;
  }
  check(game.deaths()==0,"player died riding a lift",s,frames);
  if(!returning&&wanted<=frames)check(ended,"one-way lift never reached its end",s,frames);
  ++cases;
  if(failures>10)break;
 }
 // Falling off and coming back: no floor, so only the lift holds the player.
 unsigned respawns=0;
 for(unsigned s=0;s<300&&failures<=10;++s){
  const double w=uni(StagePlay::player_width+2,120),sx=uni(100,700),sy=uni(150,330);
  const bool down=s%2;
  const double ex=down?sx:sx+(rng()%2?1:-1)*uni(50,400),ey=down?sy+uni(50,300):sy;
  const double speed=uni(200,1500);
  InteractiveStage stage;StageCheckpointSystem points;StagePlay game;
  if(!piece(stage,lift_id,ObjectKind::Platform,sx,sy,w,12)||!stage.configure_platform(lift_id,sx,sy,ex,ey,speed,true)||
     !points.add(1,sx+uni(0,w-StagePlay::player_width),sy-StagePlay::player_height)||!points.activate(1)||!game.load(stage,points)){
   check(false,"stage refused",1000+s,0);continue;
  }
  mtb::stage::PlayInput walk;walk.move=s%4<2?1:-1;
  int f=0;
  for(;f<3000&&game.deaths()==0;++f)if(!game.update(dt,walk)){check(false,"update failed",1000+s,f);break;}
  if(game.deaths()!=1){check(false,"player never fell out of the stage",1000+s,f);continue;}
  ++respawns;
  const auto* lift=game.stage().find(lift_id);
  check(lift&&lift->visual.bounds.x==sx&&lift->visual.bounds.y==sy,"lift not back at its start after the fall",1000+s,f);
  check(game.carrier()==lift_id,"player put back on a lift is not riding it",1000+s,f);
  const double offset=game.player().x-sx;
  for(int g=0;g<60;++g){
   if(!game.update(dt,{})){check(false,"update failed",1000+s,f+g);break;}
   const auto& b=game.stage().find(lift_id)->visual.bounds;
   const double feet=game.player().y+StagePlay::player_height;
   check(game.player().grounded&&game.carrier()==lift_id&&std::abs(feet-b.y)<=1e-9*(std::max)(1.0,std::abs(feet))*8,
         "player put back on a lift fell off it",1000+s,f+g);
   check(std::abs(game.player().x-b.x-offset)<=1e-6,"lift slid out from under the player put back on it",1000+s,f+g);
  }
  check(game.deaths()==1,"player died again after being put back on a lift",1000+s,f);
 }
 if(failures){std::fprintf(stderr,"stage_lift_ride_fuzz: %d failures\n",failures);return 1;}
 std::printf("stage_lift_ride_fuzz: %u lifts, %u frames riding, %u frames on stopped lifts, %u respawns on a lift: all passed\n",cases,frames_checked,stopped_frames,respawns);
 return 0;
}
