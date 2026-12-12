#include "../Source/Core/survival_character_motion.hpp"
using namespace mtb::survival;
int main(){
 ControlPolicy c;CameraPolicy camera;CharacterPose p;
 if(!advance_character(c,camera,{0,1},0.2,p)||std::abs(p.y-0.7)>1e-8)return 1;
 if(!advance_character(c,camera,{1,0},0.25,p)||p.heading!=45)return 2;
 c.select(ControlStyle::Modern);camera.select(CameraMode::Follow);
 p.camera_yaw=90;
 if(!advance_character(c,camera,{0,1,1,0},0.2,p)||std::abs(p.x-0.7)>1e-8||p.camera_yaw!=114)return 3;
 auto old=p;if(advance_character(c,camera,{0,1},-1,p)||p.x!=old.x)return 4;
 return 0;
}
