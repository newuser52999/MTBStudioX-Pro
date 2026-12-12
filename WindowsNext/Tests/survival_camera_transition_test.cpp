#include "../Source/Core/survival_camera_transition.hpp"
#include <cmath>
#include <limits>
int main(){
 using namespace mtb::survival;
 CameraTransition t;
 CameraPose a{0,0,0,170,0,60},b{10,5,-4,-170,20,90};
 if(!t.start(a,b,2)||!t.playing()||t.progress()!=0)return 1;
 if(!t.advance(1)||!t.playing())return 2;
 auto m=t.pose();
 if(m.x!=5||m.y!=2.5||m.z!=-2||m.yaw!=180||m.pitch!=10||m.fov!=75)return 3;
 if(!t.advance(1)||t.playing()||t.progress()!=1)return 4;
 auto e=t.pose();
 if(e.x!=10||e.y!=5||e.z!=-4||e.pitch!=20||e.fov!=90)return 5;
 if(!t.start(a,b,0)||t.playing()||t.pose().x!=10)return 6;
 CameraPose invalid=b;invalid.fov=180;
 if(t.start(a,invalid,1)||t.start(a,b,-1)||t.start(a,b,std::numeric_limits<double>::infinity()))return 7;
 if(t.advance(-1)||t.advance(std::numeric_limits<double>::quiet_NaN()))return 8;
 if(!t.start(a,b,5))return 9;
 t.finish();
 if(t.playing()||t.pose().x!=10)return 10;
 return 0;
}
