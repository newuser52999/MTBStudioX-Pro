// Randomised play for the stage camera and screen shake in
// Source/AppShell/play_camera.hpp. play_camera_test and play_camera_bounds_test
// pin single cases; this one runs thousands of stages of whole and fractional
// sizes, with the player walking, turning, jumping, riding a lift that moves
// the stage's top or bottom edge, and teleporting (respawns), at uneven frame
// times, plus bad values (NaN, infinities) mixed in. It checks:
//  - the camera stays finite and inside the current stage bounds every frame
//    (a stage smaller than the view sits in the middle), even while the
//    stage shrinks under an easing camera;
//  - a bad input leaves the camera exactly where it was;
//  - the whole player is on screen every frame: after a respawn of any
//    length, while running, jumping and falling, and when landing on the
//    stage's bottom floor (before play_camera_fuzz the easing could leave a
//    falling player below the screen there for a moment, and a respawn just
//    under the cut distance panned with the player off screen);
//  - a player standing still is settled on (the camera stops moving);
//  - the shake is finite, its offset never exceeds its amount, it never
//    grows without a new start, and it dies away to nothing.
#include "../Source/AppShell/play_camera.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>

using namespace mtb::app::play_camera;

namespace {

bool inside_axis(double cam,double low,double high,double span){
 if(high-low<=span)return std::abs(cam-(low-(span-(high-low))*.5))<1e-6;
 return cam>=low-1e-6&&cam<=high-span+1e-6;
}

[[noreturn]] void fail(const char* what,std::uint32_t seed,int frame){
 std::fprintf(stderr,"play_camera_fuzz: %s (seed %u, frame %d)\n",what,seed,frame);
 std::abort();
}

struct Counters { long frames=0,cuts=0,short_respawns=0,clamped=0,shrinks=0,settled=0,bad=0; };

void run_stage(std::uint32_t seed,Counters& n){
 std::mt19937 rng(seed);
 auto uni=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(rng);};
 auto chance=[&](double p){return uni(0,1)<p;};

 // A view a little like the play windows' (whole or fractional pixels).
 View view{chance(.5)?640.0:uni(480,1280),chance(.5)?360.0:uni(270,720)};
 if(chance(.3)){view.width=std::round(view.width);view.height=std::round(view.height);}
 // Stages from smaller than the view to many screens wide and tall.
 const double left=uni(-2000,2000),top=uni(-2000,2000);
 const double width=chance(.15)?uni(100,view.width):uni(view.width,view.width*8);
 const double height=chance(.2)?uni(100,view.height):uni(view.height,view.height*5);
 World world{left,top,left+width,top+height};
 const double pw=uni(12,48),ph=uni(24,96);
 const Tuning tune{};

 FollowCamera cam;
 double px=uni(world.left,world.right-pw),py=uni(world.top,world.bottom-ph);
 int facing=chance(.5)?1:-1;
 double vx=0,vy=0;
 bool riding=false;double lift_speed=0;int still=0;
 int settle_after=-1; // frame from which the camera must stop moving

 for(int frame=0;frame<900;++frame){
  ++n.frames;
  const double dt=chance(.05)?uni(0,.25):(chance(.1)?uni(1.0/240,1.0/20):1.0/60);
  const double before_x=cam.x(),before_y=cam.y();const bool was_placed=cam.placed();

  // Now and then a bad value: the camera must not move or turn into NaN.
  if(was_placed&&chance(.01)){
   const double bad=chance(.5)?std::numeric_limits<double>::quiet_NaN():
                    (chance(.5)?std::numeric_limits<double>::infinity():-std::numeric_limits<double>::infinity());
   switch(int(uni(0,5))){
    case 0:cam.update(bad,py,pw,ph,facing,dt,view,world,tune);break;
    case 1:cam.update(px,bad,pw,ph,facing,dt,view,world,tune);break;
    case 2:cam.update(px,py,bad,ph,facing,dt,view,world,tune);break;
    case 3:cam.update(px,py,pw,bad,facing,dt,view,world,tune);break;
    default:cam.update(px,py,pw,ph,facing,bad,view,world,tune);break;
   }
   ++n.bad;
   if(cam.x()!=before_x||cam.y()!=before_y)fail("a bad input moved the camera",seed,frame);
   continue;
  }

  // What the player does this frame.
  bool teleported=false,respawned=false;
  // A player told to stand still does nothing else until the time is up.
  const double roll=still>0?1.0:uni(0,1);
  if(roll<.004){ // respawn somewhere far away
   const double old_x=px,old_y=py;
   px=uni(world.left,world.right-pw);py=uni(world.top,world.bottom-ph);
   teleported=std::abs(px-old_x)>tune.cut_distance||std::abs(py-old_y)>tune.cut_distance;
   respawned=true;
   vx=vy=0;riding=false;
  }else if(roll<.02){
   vx=uni(-600,600);if(vx!=0)facing=vx<0?-1:1;
  }else if(roll<.03){
   vx=0;vy=0;still=int(uni(60,240));
  }else if(roll<.04&&!riding){
   vy=-uni(100,350); // a jump: up, then gravity brings it down
  }else if(roll<.045){
   riding=!riding;lift_speed=uni(-120,120);
  }
  if(still>0){--still;vx=vy=0;}
  else{
   vy+=900*dt;vy=std::clamp(vy,-350.0,350.0);
   if(riding)vy=lift_speed;
  }
  px+=vx*dt;py+=vy*dt;
  if(px<world.left){px=world.left;vx=-vx;facing=vx<0?-1:1;}
  if(px>world.right-pw){px=world.right-pw;vx=-vx;facing=vx<0?-1:1;}
  if(py>world.bottom-ph){py=world.bottom-ph;vy=0;}
  if(py<world.top){py=world.top;vy=0;}

  // A lift at the top of the stage can raise the top edge (the stage's
  // vertical span is the union of floors and lifts) while the camera eases.
  if(riding&&chance(.5)){
   const double move=lift_speed*dt;
   if(move>0&&world.bottom-world.top>ph*4&&py>world.top+move+ph){world.top+=move;++n.shrinks;}
  }
  if(py<world.top)py=world.top;

  cam.update(px,py,pw,ph,facing,dt,view,world,tune);
  if(!std::isfinite(cam.x())||!std::isfinite(cam.y()))fail("camera is not finite",seed,frame);
  if(!cam.placed())fail("camera not placed after a good update",seed,frame);
  if(!inside_axis(cam.x(),world.left,world.right,view.width))fail("camera left the stage sideways",seed,frame);
  if(!inside_axis(cam.y(),world.top,world.bottom,view.height))fail("camera left the stage vertically",seed,frame);
  if(world.right-world.left<=view.width||world.bottom-world.top<=view.height)++n.clamped;

  // The whole player is on screen every frame: after the first placement,
  // after a respawn of any length (a cut, or a shorter one the camera pans
  // to), while running and falling, and while landing on the stage's bottom
  // floor, where easing toward the clamped bound used to lag.
  const bool on_screen=px>=cam.x()-1e-6&&px+pw<=cam.x()+view.width+1e-6&&
                       py>=cam.y()-1e-6&&py+ph<=cam.y()+view.height+1e-6;
  if(teleported)++n.cuts;
  else if(respawned)++n.short_respawns;
  if(!on_screen)fail(teleported?"player off screen right after a respawn":
                     respawned?"player off screen after a short respawn":
                     "player left the screen while moving",seed,frame);

  // A player standing still is settled on: after a few seconds the camera
  // stops moving (to well under a pixel a frame) if the stage is also still.
  if(still>0&&!riding){
   if(settle_after<0)settle_after=frame+150;
   if(frame>=settle_after&&dt>0){
    if(std::abs(cam.x()-before_x)>.05||std::abs(cam.y()-before_y)>.05)fail("camera did not settle on a still player",seed,frame);
    ++n.settled;
   }
  }else settle_after=-1;
 }

 // reset() forgets the player, so the next update places the camera again,
 // straight onto the player with no easing.
 cam.reset();
 if(cam.placed())fail("reset left the camera placed",seed,-1);
 px=uni(world.left,world.right-pw);py=uni(world.top,world.bottom-ph);
 cam.update(px,py,pw,ph,facing,1.0/60,view,world,tune);
 if(!(px>=cam.x()-1e-6&&px+pw<=cam.x()+view.width+1e-6&&py>=cam.y()-1e-6&&py+ph<=cam.y()+view.height+1e-6))
  fail("player off screen after reset",seed,-1);
}

void run_shake(std::uint32_t seed){
 std::mt19937 rng(seed);
 auto uni=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(rng);};
 const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
 Shake shake;
 double last=0;
 for(int i=0;i<2000;++i){
  const double roll=uni(0,1);
  bool started=false;
  if(roll<.05){
   const double s=uni(-2,20),len=uni(-.1,1);
   shake.start(s,len);started=true;
  }else if(roll<.06){
   const double pick[]={nan,inf,-inf,0,-1};
   shake.start(pick[int(uni(0,5))],uni(.1,1));
   shake.start(uni(1,8),pick[int(uni(0,5))]);
  }
  const double dt=roll<.07?(uni(0,1)<.5?nan:-1.0):uni(0,.05);
  shake.advance(dt);
  const double a=shake.amount();
  if(!std::isfinite(a)||a<0)fail("shake amount not finite or negative",seed,i);
  if(!started&&a>last+1e-12)fail("shake grew without a new start",seed,i);
  if(std::abs(shake.offset_x())>a+1e-12||std::abs(shake.offset_y())>a+1e-12)fail("shake offset beyond its amount",seed,i);
  if(!shake.active()&&a!=0)fail("finished shake still moves the view",seed,i);
  last=a;
 }
 // Left alone it dies away completely.
 for(int i=0;i<200;++i)shake.advance(1.0/60);
 if(shake.active()||shake.amount()!=0||shake.offset_x()!=0||shake.offset_y()!=0)
  fail("shake never died away",seed,-1);
}

}

int main(){
 Counters n;
 for(std::uint32_t seed=1;seed<=1200;++seed)run_stage(seed,n);
 for(std::uint32_t seed=1;seed<=200;++seed)run_shake(seed);
 std::printf("play_camera_fuzz: %ld frames, %ld respawn cuts, %ld short respawns, "
             "%ld frames on a small stage, %ld frames with the top edge moving, %ld settled frames, %ld bad inputs\n",
             n.frames,n.cuts,n.short_respawns,n.clamped,n.shrinks,n.settled,n.bad);
 // The run has to have exercised what it claims to.
 assert(n.cuts>1000);
 assert(n.short_respawns>200);
 assert(n.clamped>10000);
 assert(n.shrinks>1000);
 assert(n.settled>10000);
 assert(n.bad>1000);
 return 0;
}
