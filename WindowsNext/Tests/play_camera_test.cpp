#include "../Source/AppShell/play_camera.hpp"
#include <cassert>
#include <cmath>
int main(){
 using namespace mtb::app::play_camera;
 const View view{640,360};
 const World world{0,0,1280,360};
 FollowCamera camera;
 assert(!camera.placed());

 // The first update places the camera at once, leading the player to the right
 // but never past the stage's left edge.
 camera.update(100,250,24,48,1,1.0/60,view,world);
 assert(camera.placed()&&camera.x()==0&&camera.y()==0);

 // In the middle of the stage the camera leads in the facing direction.
 camera.reset();
 camera.update(600,250,24,48,1,1.0/60,view,world);
 const double right_lead=camera.x();
 assert(std::abs(right_lead-(612+70-320))<1e-9);
 // Turning round eases the lead across instead of jumping.
 camera.update(600,250,24,48,-1,1.0/60,view,world);
 assert(camera.x()<right_lead&&camera.x()>612-70-320);
 for(int i=0;i<600;++i)camera.update(600,250,24,48,-1,1.0/60,view,world);
 assert(std::abs(camera.x()-(612-70-320))<0.5);

 // The camera never shows past the stage's right edge.
 camera.reset();
 camera.update(1250,250,24,48,1,1.0/60,view,world);
 assert(camera.x()==1280-640);

 // A stage narrower than the view sits in the middle of it.
 camera.reset();
 camera.update(100,100,24,48,1,1.0/60,view,{0,0,400,200});
 assert(camera.x()==-120&&camera.y()==-80);

 // Tall stages: the camera follows the player up and down, but only once they
 // leave the dead zone.
 const World tall{0,-400,1280,1000};
 camera.reset();
 camera.update(600,500,24,48,1,1.0/60,view,tall);
 const double start_y=camera.y();
 camera.update(600,520,24,48,1,1.0/60,view,tall);
 assert(camera.y()==start_y); // inside the dead zone
 for(int i=0;i<600;++i)camera.update(600,700,24,48,1,1.0/60,view,tall);
 assert(camera.y()>start_y+100);
 const double screen_y=700+24-camera.y();
 assert(screen_y<=360*.55+50+0.5);
 // Never below the bottom of the stage or above its top.
 for(int i=0;i<600;++i)camera.update(600,990,24,48,1,1.0/60,view,tall);
 assert(camera.y()<=1000-360+1e-9);
 camera.reset();
 camera.update(600,-390,24,48,1,1.0/60,view,tall);
 assert(camera.y()>=-400-1e-9);

 // A respawn far away is a cut, not a slow pan.
 camera.reset();
 camera.update(1200,250,24,48,1,1.0/60,view,world);
 camera.update(20,250,24,48,1,1.0/60,view,world);
 assert(camera.x()==0);

 // Bad input leaves the camera where it was.
 const double kept=camera.x();
 camera.update(std::nan(""),0,24,48,1,1.0/60,view,world);
 assert(camera.x()==kept);

 // Shake dies away to nothing and is bounded by its strength.
 Shake shake;
 assert(!shake.active()&&shake.offset_x()==0);
 shake.start(6,.3);
 assert(shake.active());
 for(int i=0;i<5;++i){shake.advance(.02);assert(std::abs(shake.offset_x())<=6&&std::abs(shake.offset_y())<=6);}
 assert(std::abs(shake.amount()-4)<1e-9);
 shake.start(2,.3); // weaker than what is left: ignored
 assert(std::abs(shake.amount()-4)<1e-9);
 for(int i=0;i<30;++i)shake.advance(.02);
 assert(!shake.active()&&shake.offset_x()==0&&shake.offset_y()==0);
 shake.start(-1,1);shake.start(1,std::nan(""));
 assert(!shake.active());

 // Bobbing stays within three pixels.
 for(int i=0;i<100;++i)assert(std::abs(bob(i*.05,i))<=3.0);
 return 0;
}
