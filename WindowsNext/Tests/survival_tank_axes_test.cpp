// Classic tank controls treat the two movement axes on their own: vertical is
// the throttle, horizontal steers. Before, both went through one round dead
// zone and were scaled to the unit circle, so W+D or a d-pad diagonal walked
// and turned at 71 % each.
#include "../Source/Core/survival_controls.hpp"
#include "../Source/Core/survival_character_motion.hpp"
#include <cmath>
#include <cstdio>
#include <random>
using namespace mtb::survival;
static bool near(double a,double b,double eps=1e-9){return std::abs(a-b)<eps;}
static ControlInput move(double x,double y,bool walk=false){ControlInput in;in.move_x=x;in.move_y=y;in.walk=walk;return in;}
#define CHECK(c,n) do{if(!(c)){std::printf("check %d failed: %s\n",n,#c);return n;}}while(0)
int main(){
 ControlPolicy c;ControlOutput o;
 CHECK(c.style()==ControlStyle::ClassicTank,1);
 // Forward and right together: full run speed and a full-rate turn.
 CHECK(c.translate(move(1,1),0,0,o),2);
 CHECK(near(o.turn,1)&&near(o.speed,3.5)&&near(o.move_x,0)&&near(o.move_y,1),3);
 // Backward and left, walking.
 CHECK(c.translate(move(-1,-1,true),90,0,o),4);
 CHECK(near(o.turn,-1)&&near(o.speed,1.5)&&near(o.move_x,-1)&&near(o.move_y,0,1e-12),5);
 // Each axis has its own dead zone: a little sideways drift while walking
 // forward does not steer, and a little forward drift while turning in place
 // does not walk.
 CHECK(c.translate(move(0.1,1),0,0,o)&&near(o.turn,0)&&near(o.speed,3.5),6);
 CHECK(c.translate(move(1,0.12),0,0,o)&&near(o.turn,1)&&near(o.speed,0),7);
 // Inside the zone is zero; past it, rescaled from the edge to full travel.
 CHECK(c.translate(move(0.15,-0.15),0,0,o)&&near(o.turn,0)&&near(o.speed,0),8);
 CHECK(c.translate(move(0.575,0),0,0,o)&&near(o.turn,0.5),9);
 CHECK(c.translate(move(0,-0.575),0,0,o)&&near(o.speed,1.75)&&near(o.move_y,-0.5),10);
 // Over-range readings are clamped, not amplified.
 CHECK(c.translate(move(3,-7),0,0,o)&&near(o.turn,1)&&near(o.speed,3.5),11);
 // A zero dead zone passes the axes straight through.
 CHECK(c.set_deadzone(0)&&c.translate(move(0.3,0.4),0,0,o)&&near(o.turn,0.3)&&near(o.speed,1.4),12);
 CHECK(c.set_deadzone(0.15),13);

 // One second of W+D in tank mode: a half turn at run speed, so the
 // character ends on a circle of radius 3.5/pi, 7/pi from the start.
 {
  CameraPolicy camera;CharacterPose pose;
  for(int i=0;i<60;++i)CHECK(advance_character(c,camera,move(1,1),1.0/60,pose),14);
  CHECK(near(std::abs(pose.heading),180,1e-6),15);
  const double travelled=std::hypot(pose.x,pose.y);
  CHECK(std::abs(travelled-7/3.141592653589793)<0.02,16);
 }

 // Modern controls are unchanged: a diagonal stays on the unit circle and
 // the dead zone stays round.
 CHECK(c.select(ControlStyle::Modern),17);
 CHECK(c.translate(move(1,1),0,0,o),18);
 CHECK(near(o.speed,3.5)&&near(o.move_x,std::sqrt(0.5))&&near(o.move_y,std::sqrt(0.5))&&near(o.turn,0),19);
 CHECK(c.translate(move(0.1,0.1),0,0,o)&&near(o.speed,0),20);

 // Random readings in tank mode: steering depends only on the horizontal
 // axis and speed only on the vertical one, both within range and with the
 // reading's sign.
 CHECK(c.select(ControlStyle::ClassicTank),21);
 std::mt19937 rng(20261224);
 std::uniform_real_distribution<double> axis(-1.5,1.5),heading(-720,720);
 for(int i=0;i<20000;++i){
  const double x=axis(rng),y=axis(rng),h=heading(rng);
  ControlOutput a,b,d;
  CHECK(c.translate(move(x,y),h,0,a),22);
  CHECK(c.translate(move(x,0),h,0,b)&&c.translate(move(0,y),h,0,d),23);
  CHECK(a.turn==b.turn&&a.speed==d.speed,24);
  CHECK(std::abs(a.turn)<=1&&a.speed>=0&&a.speed<=3.5,25);
  CHECK((a.turn==0||(a.turn>0)==(x>0))&&(a.speed==0)==(std::abs(y)<=0.15),26);
  CHECK((std::abs(x)<=0.15)==(a.turn==0),27);
  CHECK(std::hypot(a.move_x,a.move_y)<=1+1e-12,28);
 }
 std::puts("survival_tank_axes_test passed");
 return 0;
}
