// Fuzz of the one-way platform pass in PhysicsBridge::resolve_character_motion
// at fractional coordinates (platforms placed freely in the editor, bodies
// moved by a physics step). Stopped platforms only; lifts have their own tests.
//  - A body falling onto a platform from above lands flush on its top,
//    grounded and supported by it, and stays exactly there while gravity keeps
//    pulling (it never sinks through over the following frames).
//  - A body below the surface (jumping up through it, or already through it
//    and falling or walking) is never snapped onto it, and a body jumping off
//    its top leaves it.
//  - Walking along touching platforms at the same height never drops the body
//    or moves it vertically; walking off the end lets it fall.
//  - Landing never puts the body inside a solid block above the platform.
#include "../Source/Core/stage_physics_basic.hpp"
#include "../Source/Core/stage_objects.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

using namespace mtb::stage;
using mtb::scene2d::Bounds;

namespace {
int failures=0;
void check(bool ok,const char* what,unsigned seed){
 if(ok)return;
 if(++failures<=10)std::fprintf(stderr,"stage_one_way_platform_fuzz: %s (case %u)\n",what,seed);
}
double rounding(double a,double b){return 1e-9*(std::max)({1.0,std::abs(a),std::abs(b)});}
bool overlaps(const Bounds& a,const Bounds& b){
 const double t=1e-9*(std::max)({1.0,std::abs(a.x),std::abs(a.y),std::abs(b.x),std::abs(b.y)});
 return a.x<b.x+b.width-t&&b.x<a.x+a.width-t&&a.y<b.y+b.height-t&&b.y<a.y+a.height-t;
}
InteractiveObject platform(std::uint64_t id,Bounds b){InteractiveObject o;o.visual.id=id;o.kind=ObjectKind::Platform;o.visual.bounds=b;return o;}
InteractiveObject block(std::uint64_t id,Bounds b){InteractiveObject o;o.visual.id=id;o.kind=ObjectKind::Static;o.visual.bounds=b;return o;}
}

int main(){
 BasicPhysics basic;PhysicsBridge bridge;
 if(!bridge.select(PhysicsProvider::External,basic.callbacks())||!bridge.register_character({1,0,0,0,0})){
  std::fprintf(stderr,"stage_one_way_platform_fuzz: bridge setup failed\n");return 1;
 }
 std::mt19937 rng(20261219u);
 auto uni=[&](double lo,double hi){return std::uniform_real_distribution<double>(lo,hi)(rng);};
 const double dt=1.0/60.0;
 unsigned landings=0,rests=0,jumps=0,walks=0,held=0;

 // Falling onto a single platform, then resting under gravity.
 for(unsigned s=0;s<4000;++s){
  InteractiveStage stage;
  const double scale=s%4==0?uni(0.01,1):s%4==1?uni(1,50):s%4==2?uni(50,2000):uni(2000,60000);
  const Bounds top{uni(-5,5)*scale,uni(-5,5)*scale,uni(1,4)*scale,uni(.05,1)*scale};
  if(!stage.add(platform(5,top))){check(false,"platform refused",s);continue;}
  const double w=uni(.2,.9)*top.width,h=uni(.3,1.5)*scale;
  Bounds body{top.x+uni(0,top.width-w),top.y-h-uni(0,.4)*h,w,h};
  bool landed=false;
  for(int f=0;f<40;++f){
   Bounds to=body;to.y+=uni(.001,.3)*h; // gravity pulls a little
   // A frame where the controller asks to stay put: like solid ground, only a
   // downward move counts as landing, so the body is left exactly where it is
   // and the next pull of gravity finds the platform again.
   const bool stay=landed&&f%3==0;if(stay)to.y=body.y;
   PhysicsBridge::CharacterResolution r;
   if(!bridge.resolve_character_motion(stage,1,body,to,dt,r)){check(false,"resolve refused a valid move",s);break;}
   const double bottom=r.bounds.y+r.bounds.height;
   check(bottom<=top.y+rounding(bottom,top.y),"body ended inside the platform",s);
   check(r.bounds.y>=body.y-rounding(r.bounds.y,body.y),"falling body was lifted",s);
   if(stay){
    check(r.bounds.y==body.y&&r.bounds.x==body.x,"body asked to stay put was moved",s);
   }else if(landed){
    check(r.grounded&&r.support_platform==5,"resting body lost the platform",s);
    check(r.bounds.y==body.y,"resting body moved on the platform",s);
    if(r.bounds.y!=body.y&&failures<=3)std::fprintf(stderr,"  top %.17g body y %.17g h %.17g -> %.17g\n",top.y,body.y,h,r.bounds.y);
    ++rests;
   }else if(r.grounded){
    check(r.support_platform==5,"landed without naming the platform",s);
    check(std::abs(bottom-top.y)<=rounding(bottom,top.y),"landed body not flush with the platform",s);
    landed=true;++landings;
   }else check(r.bounds.y==to.y,"free fall above the platform was changed",s);
   body=r.bounds;
  }
  check(landed,"falling body never landed",s);
 }

 // Jumping up from below the surface never snaps onto the platform.
 for(unsigned s=0;s<4000;++s){
  InteractiveStage stage;
  const double scale=uni(.05,5000);
  const Bounds top{0,uni(-3,3)*scale,uni(1,4)*scale,uni(.05,1)*scale};
  if(!stage.add(platform(5,top))){check(false,"platform refused",s);continue;}
  const double w=uni(.2,.9)*top.width,h=uni(.3,1.5)*scale;
  // Bottom clearly below the surface: more than the landing tolerance.
  const double sink=(std::min)(1.0,h*.05)*uni(1.5,20)+rounding(top.y,h)*10;
  Bounds body{uni(0,top.width-w),top.y-h+sink,w,h};
  Bounds to=body;
  const unsigned kind=s%4;
  if(kind==0)to.y-=uni(.001,.9)*h;      // jumping up through it from below
  else if(kind==1){to.y+=uni(0,.3)*h;to.x+=uni(-.2,.2)*w;} // already through it, falling or walking
  else if(kind==2){body.y=top.y-h;to=body;to.y-=uni(.001,.9)*h;} // jumping off its top
  else{ // starting up from just inside the landing band, not out of it yet
   const double band=(std::min)(1.0,h*.05);
   body.y=top.y-h+band*uni(.2,.9);to=body;to.y-=(body.y+h-top.y)*uni(.05,.8);
  }
  PhysicsBridge::CharacterResolution r;
  if(!bridge.resolve_character_motion(stage,1,body,to,dt,r)){check(false,"resolve refused a jump",s);continue;}
  check(!r.grounded&&r.support_platform==0&&r.bounds.y==to.y&&r.bounds.x==to.x,
        kind==0?"jumping body snapped onto the platform":kind==1?"body below the surface snapped up onto it":kind==2?"body jumping off the platform was held on it":"body rising inside the landing band was snapped up",s);
  ++jumps;
 }

 // Walking across touching platforms at the same height, then off the end.
 for(unsigned s=0;s<1500;++s){
  InteractiveStage stage;
  const double scale=uni(.1,3000),y=uni(-4,4)*scale,width=uni(.5,2)*scale,x0=uni(-4,4)*scale;
  const unsigned count=2+static_cast<unsigned>(rng()%4);
  for(unsigned i=0;i<count;++i)if(!stage.add(platform(10+i,{x0+width*static_cast<double>(i),y,width,uni(.05,.5)*scale})))check(false,"platform refused",s);
  const double w=uni(.1,.4)*width,h=uni(.3,1.2)*scale;
  Bounds body{x0+uni(0,width-w),y-h-uni(0,.1)*h,w,h};
  PhysicsBridge::CharacterResolution r;
  for(int f=0;f<10&&!r.grounded;++f){Bounds to=body;to.y+=.05*h;if(bridge.resolve_character_motion(stage,1,body,to,dt,r))body=r.bounds;}
  if(!r.grounded){check(false,"body never landed before walking",s);continue;}
  const double rest_y=body.y,step=uni(.02,.3)*w,end=x0+width*static_cast<double>(count);
  bool fell=false;
  for(int f=0;f<4000&&!fell;++f){
   Bounds to=body;to.x+=step;to.y+=uni(.001,.02)*h;
   if(!bridge.resolve_character_motion(stage,1,body,to,dt,r)){check(false,"walk step refused",s);break;}
   const bool over=r.bounds.x<end-rounding(r.bounds.x,end);
   if(over){
    check(r.grounded&&r.bounds.y==rest_y,"walking body dropped or moved on the platforms",s);
    check(!r.hit_right&&r.bounds.x==to.x,"walking body caught on a platform seam",s);
   }else{fell=true;check(!r.grounded&&r.bounds.y==to.y,"body walked off the end but did not fall",s);}
   body=r.bounds;
  }
  check(fell,"body never walked off the end",s);
  ++walks;
 }

 // A solid block close over the platform: the body is never put inside it.
 for(unsigned s=0;s<4000;++s){
  InteractiveStage stage;
  const double scale=uni(.1,3000);
  const Bounds top{0,uni(-3,3)*scale,uni(1,4)*scale,uni(.05,1)*scale};
  const double w=uni(.2,.9)*top.width,h=uni(.3,1.5)*scale,x=uni(0,top.width-w);
  const double gap=h+uni(-.02,.02)*h; // the room under the block: just too small to just enough
  const Bounds roof{x-uni(0,.5)*w,top.y-gap-uni(.1,1)*scale,w*uni(1,2),0};
  Bounds roof_b=roof;roof_b.height=top.y-gap-roof.y;
  if(!stage.add(platform(5,top))||!stage.add(block(6,roof_b))){check(false,"setup refused",s);continue;}
  // Resting just inside the platform's landing tolerance, falling a little.
  const double inside=(std::min)(1.0,h*.05)*uni(0,.9);
  Bounds body{x,top.y-h+inside,w,h};
  if(overlaps(body,roof_b))continue; // would start inside the roof
  Bounds to=body;to.y+=uni(0,.05)*h;
  PhysicsBridge::CharacterResolution r;
  if(!bridge.resolve_character_motion(stage,1,body,to,dt,r)){check(false,"resolve refused",s);continue;}
  check(!overlaps(r.bounds,roof_b),"landing put the body inside the block above",s);
  if(r.support_platform==0)++held;
 }

 std::printf("stage_one_way_platform_fuzz: %u landings, %u resting frames, %u jumps, %u walks, %u held under a block, %d failures\n",landings,rests,jumps,walks,held,failures);
 if(landings<3500||rests<40000||jumps<3500||walks<1400){std::fprintf(stderr,"stage_one_way_platform_fuzz: too few cases exercised\n");return 2;}
 return failures?1:0;
}
