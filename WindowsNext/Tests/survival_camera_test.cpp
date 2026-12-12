#include "../Source/Core/survival_camera.hpp"
#include <limits>
int main(){
 using namespace mtb::survival;
 CameraPolicy c;
 if(c.mode()!=CameraMode::Fixed||c.developer_access()||c.time_scale()!=1.0)return 1;
 if(c.select(CameraMode::FreeDebug)||c.set_time_scale(0.5))return 2;
 if(!c.select(CameraMode::Follow)||!c.select(CameraMode::FirstPerson))return 3;
 if(!c.set_fov(150)||c.fov_degrees()!=120)return 4;
 if(!c.set_fov(1)||c.fov_degrees()!=30)return 5;
 if(c.set_fov(std::numeric_limits<double>::quiet_NaN())||c.fov_degrees()!=30)return 6;
 c.set_developer_access(true);
 if(!c.select(CameraMode::FreeDebug)||!c.set_time_scale(0.5)||c.time_scale()!=0.5)return 7;
 if(!c.set_time_scale(99)||c.time_scale()!=4.0)return 8;
 if(c.set_time_scale(std::numeric_limits<double>::infinity())||c.time_scale()!=4)return 9;
 if(c.select(static_cast<CameraMode>(999))||c.mode()!=CameraMode::FreeDebug)return 10;
 c.set_developer_access(false);
 if(c.mode()!=CameraMode::Fixed||c.time_scale()!=1||c.developer_access())return 11;
 if(!c.select(CameraMode::FirstPerson)||c.select(CameraMode::FreeDebug))return 12;
 return 0;
}
