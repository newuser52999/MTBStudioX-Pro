// Hit knockback in the fighting preview through the MTBX physics bridge
// (fighting_knockback.hpp over FightingPhysicsRuntime).
#include "../Source/Core/fighting_knockback.hpp"
#include "../Source/Core/fighting_movement.hpp"
#include <cassert>
#include <cmath>
#include <limits>
using namespace mtb::fighting;
using Arena=std::array<mtb::scene2d::Bounds,2>;
static const double dt=0.01;
static bool run(FightingKnockback& k,Arena& p,int steps){
 for(int i=0;i<steps;++i)if(!k.step(p,dt))return false;
 return true;
}
int main(){
 Arena p{{{100,0,40,100},{300,0,40,100}}};
 FightingKnockback k;
 assert(!k.ready()&&!k.hit(2,0));                     // not started
 assert(k.reset(p,640)&&k.ready()&&!k.sliding());
 // Nothing hit: steps leave walking alone.
 Arena same=p;assert(run(k,same,50)&&same[0].x==100&&same[1].x==300);

 // Fighter 2, hit from the left, slides right, slows down and stops.
 assert(k.hit(2,p[0].x+20));
 assert(k.slide_speed(2)>0&&k.slide_speed(1)==0);
 assert(run(k,p,10)&&p[1].x>300&&p[0].x==100);
 const double early=p[1].x;
 assert(run(k,p,200)&&!k.sliding());
 const double stopped=p[1].x;
 assert(stopped>early&&stopped<300+320/FightingKnockback::friction+20);   // about speed/friction
 assert(run(k,p,50)&&p[1].x==stopped);                    // stays put
 assert(p[0].y==0&&p[1].y==0);                            // no vertical drift

 // Hit from the right: slides left.
 Arena q{{{300,0,40,100},{500,0,40,100}}};
 assert(k.reset(q,640)&&k.hit(1,q[1].x+20)&&k.slide_speed(1)<0);
 assert(run(k,q,200)&&q[0].x<300&&q[0].x>=0);

 // The arena edge stops the slide.
 Arena edge{{{560,0,40,100},{100,0,40,100}}};
 assert(k.reset(edge,640)&&k.hit(1,edge[1].x,2000));
 assert(run(k,edge,100)&&edge[0].x<=600+1e-9&&edge[0].x>=590&&!k.sliding());
 Arena left{{{20,0,40,100},{400,0,40,100}}};
 assert(k.reset(left,640)&&k.hit(1,left[1].x,2000)&&run(k,left,100)&&left[0].x>=0&&left[0].x<=1e-9);

 // A slide never carries one fighter through the other.
 Arena close{{{100,0,40,100},{150,0,40,100}}};
 assert(k.reset(close,640)&&k.hit(1,0,3000));             // pushed right, toward fighter 2
 assert(run(k,close,100));
 assert(close[1].x-close[0].x>=40-1e-9&&!k.sliding());

 // Walking and sliding together, as in the preview loop.
 Arena both{{{100,0,40,100},{300,0,40,100}}};
 std::array<mtb::input::GamepadState,2> pads{};
 pads[0].connected=true;pads[0].lx=1;                       // fighter 1 walks right
 assert(k.reset(both,640)&&k.hit(2,both[0].x));
 for(int i=0;i<300;++i){
  assert(move_fighters(both,pads,640,180,dt)&&k.step(both,dt));
  assert(both[1].x-both[0].x>=40-1e-9);                     // never pass
  assert(both[0].x>=0&&both[1].x<=600+1e-9);
 }

 // The side comes from where the fighters stand now, not where the round
 // started: fighter 2 walked right past its start and fighter 1 followed, so
 // a hit from the left still sends fighter 2 right (it used to slide left,
 // into the attacker, from its stale round-start spot).
 Arena walked{{{100,0,40,100},{500,0,40,100}}};
 assert(k.reset(walked,640));
 walked[0].x=510;walked[1].x=560;
 assert(k.step(walked,dt)&&walked[0].x==510&&walked[1].x==560);
 assert(k.hit(2,walked[0].x+20)&&k.slide_speed(2)>0);

 // The slide moves every frame by speed times the frame time (the bridge's
 // 1/60 s world step used to move it on three frames in five at 100 Hz).
 Arena smooth{{{100,0,40,100},{300,0,40,100}}};
 assert(k.reset(smooth,640)&&k.hit(2,0));
 for(int i=0;i<10;++i){
  const double v=k.slide_speed(2),x=smooth[1].x;
  assert(k.step(smooth,dt)&&std::abs(smooth[1].x-x-v*dt)<1e-9);
 }

 // Bad input is refused and leaves positions alone.
 Arena keep{{{100,0,40,100},{300,0,40,100}}};
 assert(k.reset(keep,640));
 const double nan=std::numeric_limits<double>::quiet_NaN();
 assert(!k.hit(3,0)&&!k.hit(1,nan)&&!k.hit(1,0,-1)&&!k.hit(1,0,nan));
 assert(k.hit(2,0));
 Arena broken=keep;broken[0].x=nan;
 assert(!k.step(broken,dt));
 assert(!k.step(keep,nan)&&!k.step(keep,1.0));
 assert(!k.reset(keep,0)&&!k.reset(keep,nan)&&!k.ready());
 return 0;
}
