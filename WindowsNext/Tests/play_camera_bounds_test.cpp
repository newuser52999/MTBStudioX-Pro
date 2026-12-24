// Edge cases for the play camera raised in Codex's handoff on f8c912d:
// a teleport hidden by stage clamping, and a stage whose bounds shrink while
// the camera is easing. Both fail on the header before this change.
#include "../Source/AppShell/play_camera.hpp"
#include <cassert>
#include <cmath>
#include <limits>

using namespace mtb::app::play_camera;

static bool inside(double cam,double low,double high,double span){
 if(high-low<=span)return std::abs(cam-(low-(span-(high-low))*.5))<1e-9;
 return cam>=low-1e-9&&cam<=high-span+1e-9;
}

int main(){
 const View view{640,360};
 const double dt=1.0/60;

 // 1. A jump from x=20 to x=900 on a 960-wide stage with a 640-wide view.
 // The clamped camera target only moves 320 px (less than the cut distance),
 // but the player moved 880 px, so the camera cuts and the player is on screen
 // on the very next frame.
 {
  const World world{0,0,960,360};
  FollowCamera cam;
  cam.update(20,200,32,48,1,dt,view,world);
  assert(cam.x()==0);
  cam.update(900,200,32,48,1,dt,view,world);
  assert(cam.x()==320);
  assert(900>=cam.x()&&900+32<=cam.x()+view.width);
  // The lead snaps with the cut, so the following frame does not drift.
  const double after=cam.x();
  cam.update(900,200,32,48,1,dt,view,world);
  assert(cam.x()==after);
 }

 // 2. Ordinary running still pans: 5 px a frame is never a cut.
 {
  const World world{0,0,4000,360};
  FollowCamera cam;
  cam.update(600,200,32,48,1,dt,view,world);
  double px=600,prev=cam.x();
  for(int i=0;i<30;++i){
   px+=5;cam.update(px,200,32,48,1,dt,view,world);
   const double target=px+16+70-320;
   assert(cam.x()>=prev&&cam.x()<target); // easing behind the player, not snapped
   prev=cam.x();
  }
 }

 // 3. A vertical teleport (respawn far below) also cuts.
 {
  const World tall{0,-1000,1280,1000};
  FollowCamera cam;
  cam.update(600,-900,24,48,1,dt,view,tall);
  cam.update(600,800,24,48,1,dt,view,tall);
  assert(800>=cam.y()&&800+48<=cam.y()+view.height);
 }

 // 4. A lift raises the world top from -400 to -370 while the camera rests on
 // the old top. The camera must never show above the new top, on any frame.
 {
  const World before{0,-400,960,360};
  const World lifted{0,-370,960,360};
  FollowCamera cam;
  cam.update(400,-380,32,48,1,dt,view,before);
  assert(cam.y()==-400);
  for(int i=0;i<120;++i){
   cam.update(400,-350,32,48,1,dt,view,lifted);
   assert(inside(cam.y(),lifted.top,lifted.bottom,view.height));
   assert(inside(cam.x(),lifted.left,lifted.right,view.width));
  }
  // The same holds horizontally when the right edge pulls in.
  const World wide{0,0,1600,360},narrow{0,0,1200,360};
  FollowCamera h;
  h.update(1500,200,32,48,1,dt,view,wide);
  assert(h.x()==1600-640);
  for(int i=0;i<60;++i){
   h.update(1150,200,32,48,1,dt,view,narrow);
   assert(inside(h.x(),narrow.left,narrow.right,view.width));
  }
 }

 // 5. A stage that shrinks below the view width centres at once instead of
 // easing through out-of-bounds positions.
 {
  FollowCamera cam;
  cam.update(600,200,24,48,1,dt,view,{0,0,1280,360});
  cam.update(150,200,24,48,1,dt,view,{0,0,400,360});
  assert(cam.x()==-120);
 }

 // 6. Existing finite-input guards still hold, and a NaN frame does not
 // corrupt the remembered player position used for cut detection.
 {
  const World world{0,0,1280,360};
  const double nan=std::numeric_limits<double>::quiet_NaN();
  FollowCamera cam;
  cam.update(600,200,24,48,1,dt,view,world);
  const double x=cam.x(),y=cam.y();
  cam.update(nan,200,24,48,1,dt,view,world);
  cam.update(600,200,24,48,1,dt,view,{0,0,nan,360});
  assert(cam.x()==x&&cam.y()==y);
  cam.update(605,200,24,48,1,dt,view,world);
  assert(std::isfinite(cam.x())&&cam.x()>x&&cam.x()<x+5); // eased, no cut
 }

 // 7. reset() forgets the player, so the next placement is a clean first frame.
 {
  const World world{0,0,1280,360};
  FollowCamera cam;
  cam.update(600,200,24,48,1,dt,view,world);
  cam.reset();
  assert(!cam.placed());
  cam.update(100,200,24,48,1,dt,view,world);
  assert(cam.placed()&&cam.x()==0);
 }
 return 0;
}
