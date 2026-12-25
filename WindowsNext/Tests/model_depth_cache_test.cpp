#include "../Source/Core/model_depth_cache.hpp"
#include <iostream>

int main(){
 using namespace mtb::model;
 Camera c;
 DepthCache cache;
 const DepthPasses both{true,true},shadow{true,false},view{false,true},none{};
 auto submit=[&](DepthPasses expected){
  const auto passes=cache.required(c);
  if(passes!=expected)return false;
  cache.complete(c,passes);
  return true;
 };
 if(cache.required(c)!=both||cache.required(c)!=both||!submit(both)||!submit(none))return 1;
 c.skin=true;c.skinMaterial=3;c.metal=true;c.exposure=1;c.environmentYaw=45;c.floor=0;c.profile=true;
 if(!submit(none))return 2;
 c.keyX=-c.keyX;
 if(!submit(shadow))return 3;
 for(float* value:{&c.pitch,&c.distance,&c.panX,&c.panY}){
  *value+=1;
  if(!submit(view))return 4;
 }
 c.yaw+=30;
 if(!submit(both))return 5;
 cache.resize();
 if(!submit(view))return 6;
 c.ao=c.shadow=false;c.yaw+=1;
 if(!submit(none))return 7;
 c.ao=true;
 if(!submit(view))return 8;
 c.shadow=true;
 if(!submit(shadow))return 9;
 cache.invalidate();
 if(!submit(both))return 10;
 c.ao=false;c.contact=true;
 cache.resize();
 if(!submit(view))return 11;
 c.shadow=false;cache.resize();
 if(!submit(none))return 12;
 c.dof=true;
 if(!submit(view))return 13;
 c.fStop=4;c.focusOffset=.4f;
 if(!submit(none))return 14;
 c.dof=false;c.skin=true;c.scattering=.008f;
 cache.resize();
 if(!submit(view))return 15;
 c.scattering=.02f;
 if(!submit(none))return 16;
 c.skin=false;cache.resize();
 if(!submit(none))return 17;
 std::cout<<"Depth dependencies, disabled passes, resize and invalidation passed\n";
}
