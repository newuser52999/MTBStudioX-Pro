#include "../Source/Core/survival_motion_providers.hpp"
using namespace mtb::survival;
int main(){
 MotionProviders p;ControlPolicy c;CameraPolicy camera;CharacterPose pose;
 if(p.select(PhysicsProvider::MTBX1)||p.selected()!=PhysicsProvider::SceneFallback)return 1;
 if(!p.advance(c,camera,{0,1},0.2,pose,1,1,{})||pose.y<0.69)return 2;
 if(!p.add(PhysicsProvider::MTBX1,[](auto const&,auto const&,auto const&,double,auto& next,double,double,auto const&){next.x=42;return false;}))return 3;\n if(p.add(PhysicsProvider::MTBX1,[](auto const&,auto const&,auto const&,double,auto& next,double,double,auto const&){next.x=99;return true;}))return 6;
 if(!p.select(PhysicsProvider::MTBX1)||p.advance(c,camera,{},0.1,pose,1,1,{})||pose.x!=0)return 4;
 if(!p.select(PhysicsProvider::SceneFallback))return 5;
 return 0;
}
