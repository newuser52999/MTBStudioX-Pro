// BridgeMotion is the MTBX1 provider Survival Horror play mode uses for every
// step, but survival_bridge_motion_test reaches it only through SurvivalPlay. This
// test drives it directly: walls stop and slide the player like the built-in
// scene motion, a door that opens between steps lets the player through, a
// teleport or respawn by the host is not undone, a size change re-attaches
// the body, and a refused step leaves the host's pose untouched.
#include "../Source/Core/survival_bridge_motion.hpp"
#include "../Source/Core/survival_collision.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>
using namespace mtb::survival;
using mtb::scene2d::Bounds;
#define CHECK(c,n) do{if(!(c)){std::printf("check %d failed: %s\n",n,#c);return n;}}while(0)
static ControlInput move(double x,double y){ControlInput in;in.move_x=x;in.move_y=y;return in;}
static bool overlaps(const CharacterPose& p,double w,double h,const Bounds& b){
 return p.x<b.x+b.width-1e-9&&b.x<p.x+w-1e-9&&p.y<b.y+b.height-1e-9&&b.y<p.y+h-1e-9;
}
int main(){
 constexpr double dt=1.0/60,size=0.6;
 ControlPolicy modern;CHECK(modern.select(ControlStyle::Modern),1);
 CameraPolicy camera;
 const ControlPolicy tank;

 // Open floor: the bridge moves exactly as the built-in scene motion does.
 {
  BridgeMotion bridge;
  CharacterPose a,b;a.x=b.x=2;a.y=b.y=2;
  const std::vector<Bounds> none;
  for(int i=0;i<90;++i){
   const auto in=move(std::sin(i*0.1),std::cos(i*0.07));
   CHECK(bridge.solve(modern,camera,in,dt,a,size,size,none),2);
   CHECK(advance_with_collision(modern,camera,in,dt,b,size,size,none),3);
   CHECK(std::abs(a.x-b.x)<1e-9&&std::abs(a.y-b.y)<1e-9&&std::abs(a.heading-b.heading)<1e-9,4);
  }
  CHECK(bridge.ready(),5);
 }

 // Walking into a wall stops flush at its face and never inside it, and a
 // diagonal push slides along it.
 {
  BridgeMotion bridge;
  const std::vector<Bounds> walls{{5,0,1,10}};
  CharacterPose p;p.x=3;p.y=2;
  for(int i=0;i<120;++i){CHECK(bridge.solve(modern,camera,move(1,0),dt,p,size,size,walls),6);CHECK(!overlaps(p,size,size,walls[0]),7);}
  CHECK(std::abs(p.x+size-5)<1e-6&&std::abs(p.y-2)<1e-9,8);
  const double y=p.y;
  for(int i=0;i<30;++i)CHECK(bridge.solve(modern,camera,move(1,1),dt,p,size,size,walls),9);
  CHECK(std::abs(p.x+size-5)<1e-6&&p.y>y+0.5&&!overlaps(p,size,size,walls[0]),10);
  // Moving away from the face works at once.
  const double x=p.x;
  CHECK(bridge.solve(modern,camera,move(-1,0),dt,p,size,size,walls)&&p.x<x,11);
 }

 // Same with tank controls into a wall below (positive y is up the stick).
 {
  BridgeMotion bridge;
  const std::vector<Bounds> walls{{0,6,10,1}};
  CharacterPose p;p.x=2;p.y=4;
  for(int i=0;i<120;++i)CHECK(bridge.solve(tank,camera,move(0,1),dt,p,size,size,walls),12);
  CHECK(std::abs(p.y+size-6)<1e-6&&!overlaps(p,size,size,walls[0]),13);
 }

 // A wall built from touching one-unit tiles: sliding along it never
 // catches on a seam, in either direction along either axis.
 {
  std::vector<Bounds> column,row;
  for(int i=0;i<10;++i){column.push_back({5,double(i),1,1});row.push_back({double(i),6,1,1});}
  BridgeMotion bridge;
  CharacterPose p;p.x=3;p.y=0.5;
  for(int i=0;i<60;++i)CHECK(bridge.solve(modern,camera,move(1,0),dt,p,size,size,column),51);
  for(int i=0;i<120;++i)CHECK(bridge.solve(modern,camera,move(1,1),dt,p,size,size,column),52);
  CHECK(std::abs(p.x+size-5)<1e-6&&p.y>0.5+120*dt*3.5*0.7-0.05,53);
  const double top=p.y;
  for(int i=0;i<120;++i)CHECK(bridge.solve(modern,camera,move(1,-1),dt,p,size,size,column),54);
  CHECK(std::abs(p.x+size-5)<1e-6&&p.y<top-120*dt*3.5*0.7+0.05,55);
  BridgeMotion under;
  CharacterPose q;q.x=0.5;q.y=4;
  for(int i=0;i<60;++i)CHECK(under.solve(modern,camera,move(0,1),dt,q,size,size,row),56);
  for(int i=0;i<120;++i)CHECK(under.solve(modern,camera,move(1,1),dt,q,size,size,row),57);
  CHECK(std::abs(q.y+size-6)<1e-6&&q.x>0.5+120*dt*3.5*0.7-0.05,58);
 }

 // A door: closed it stops the player, opened between steps it does not.
 {
  BridgeMotion bridge;
  const Bounds wall{5,0,1,3},door{5,3,1,1},wall2{5,4,1,3};
  std::vector<Bounds> closed{wall,door,wall2},open{wall,wall2};
  CharacterPose p;p.x=3;p.y=3.2;
  for(int i=0;i<90;++i)CHECK(bridge.solve(modern,camera,move(1,0),dt,p,size,size,closed),14);
  CHECK(std::abs(p.x+size-5)<1e-6,15);
  for(int i=0;i<90;++i)CHECK(bridge.solve(modern,camera,move(1,0),dt,p,size,size,open),16);
  CHECK(p.x>6,17);
  // And it shuts behind: walking back stops on the far face.
  for(int i=0;i<120;++i)CHECK(bridge.solve(modern,camera,move(-1,0),dt,p,size,size,closed),18);
  CHECK(std::abs(p.x-6)<1e-6,19);
 }

 // The host may teleport (respawn, reset) between steps: the next step
 // starts from the host's pose, not from where the body was.
 {
  BridgeMotion bridge;
  const std::vector<Bounds> walls{{5,0,1,10}};
  CharacterPose p;p.x=3;p.y=2;
  for(int i=0;i<30;++i)CHECK(bridge.solve(modern,camera,move(1,0),dt,p,size,size,walls),20);
  p.x=8;p.y=8; // other side of the wall
  CHECK(bridge.solve(modern,camera,move(0,0),dt,p,size,size,walls),21);
  CHECK(p.x==8&&p.y==8,22);
  CHECK(bridge.solve(modern,camera,move(-1,0),dt,p,size,size,walls)&&p.x<8&&p.x>6,23);
  // The wall now blocks from this side.
  for(int i=0;i<120;++i)CHECK(bridge.solve(modern,camera,move(-1,0),dt,p,size,size,walls),24);
  CHECK(std::abs(p.x-6)<1e-6,25);
 }

 // A new size re-attaches the body and is used for collision.
 {
  BridgeMotion bridge;
  const std::vector<Bounds> walls{{5,0,1,10}};
  CharacterPose p;p.x=3;p.y=2;
  for(int i=0;i<120;++i)CHECK(bridge.solve(modern,camera,move(1,0),dt,p,0.6,0.6,walls),26);
  CHECK(std::abs(p.x+0.6-5)<1e-6,27);
  p.x=3;
  for(int i=0;i<120;++i)CHECK(bridge.solve(modern,camera,move(1,0),dt,p,1.2,1.2,walls),28);
  CHECK(std::abs(p.x+1.2-5)<1e-6&&bridge.ready(),29);
 }

 // Refused steps leave the pose untouched and the next good step works.
 {
  BridgeMotion bridge;
  const std::vector<Bounds> walls{{5,0,1,10}};
  CharacterPose p;p.x=3;p.y=2;
  CHECK(bridge.solve(modern,camera,move(1,0),dt,p,size,size,walls),30);
  const CharacterPose kept=p;
  const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
  for(double bad:{0.0,-dt,0.3,nan,inf}){
   CHECK(!bridge.solve(modern,camera,move(1,0),bad,p,size,size,walls),31);
   CHECK(p.x==kept.x&&p.y==kept.y&&p.heading==kept.heading,32);
  }
  for(double bad:{0.0,-1.0,nan,inf}){
   CHECK(!bridge.solve(modern,camera,move(1,0),dt,p,bad,size,walls),33);
   CHECK(p.x==kept.x&&p.y==kept.y,34);
   CHECK(!bridge.solve(modern,camera,move(1,0),dt,p,size,bad,walls),35);
   CHECK(p.x==kept.x&&p.y==kept.y,36);
  }
  CharacterPose lost=p;lost.x=nan;
  CHECK(!bridge.solve(modern,camera,move(1,0),dt,lost,size,size,walls),37);
  CHECK(std::isnan(lost.x)&&lost.y==kept.y,38);
  ControlInput broken=move(nan,inf);
  CharacterPose q=p;
  const bool r=bridge.solve(modern,camera,broken,dt,q,size,size,walls);
  CHECK(!r||(std::isfinite(q.x)&&std::isfinite(q.y)),39);
  if(!r)CHECK(q.x==kept.x&&q.y==kept.y,40);
  // Back to normal after all that.
  CHECK(bridge.solve(modern,camera,move(1,0),dt,p,size,size,walls)&&p.x>kept.x,41);
 }

 // Empty or zero-sized solids are skipped, not refused.
 {
  BridgeMotion bridge;
  const std::vector<Bounds> walls{{4,0,0,10},{4,2,10,0},{}};
  CharacterPose p;p.x=3;p.y=2;
  for(int i=0;i<60;++i)CHECK(bridge.solve(modern,camera,move(1,0),dt,p,size,size,walls),42);
  CHECK(p.x>5,43);
 }

 // Installed as the MTBX1 provider through MotionProviders.
 {
  BridgeMotion bridge;MotionProviders providers;
  CHECK(bridge.install(providers)&&providers.select(PhysicsProvider::MTBX1),44);
  const std::vector<Bounds> walls{{5,0,1,10}};
  CharacterPose p;p.x=3;p.y=2;
  for(int i=0;i<120;++i)CHECK(providers.advance(modern,camera,move(1,0),dt,p,size,size,walls),45);
  CHECK(std::abs(p.x+size-5)<1e-6,46);
 }

 // Random walks in a walled room: never inside a wall, always finite,
 // never outside the room.
 {
  std::mt19937 rng(20261224);
  std::uniform_real_distribution<double> axis(-1.2,1.2);
  const std::vector<Bounds> room{{0,0,20,1},{0,11,20,1},{0,0,1,12},{19,0,1,12},{6,3,2,2},{12,6,1,4},{9,8.4,0.2,0.2}};
  for(int run=0;run<2;++run){
   BridgeMotion bridge;
   CharacterPose p;p.x=2;p.y=2;
   const ControlPolicy& c=run?tank:modern;
   ControlInput in;
   for(int i=0;i<6000;++i){
    if(i%20==0)in=move(axis(rng),axis(rng));
    CHECK(bridge.solve(c,camera,in,dt,p,size,size,room),47);
    CHECK(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.heading),48);
    for(const auto& w:room)if(overlaps(p,size,size,w)){std::printf("run %d step %d at %.9f %.9f\n",run,i,p.x,p.y);CHECK(false,49);}
    CHECK(p.x>=1-1e-6&&p.x+size<=19+1e-6&&p.y>=1-1e-6&&p.y+size<=11+1e-6,50);
   }
  }
 }
 std::puts("survival_bridge_direct_test passed");
 return 0;
}
