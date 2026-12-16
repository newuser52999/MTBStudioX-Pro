#include "../Source/Core/fps_viewport_scale_policy.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
using namespace mtb::fps;
int main(){
    SplitScreenRoster roster;
    if(!roster.configure({10,4,4,false})||!roster.join(10,10,0)||
       !roster.join(20,10,1)||!roster.join(30,10,2))return 1;
    LocalViewportLayout layout;
    if(!roster.local_viewports(1921,1081,TwoPlayerLayout::Stacked,layout))return 2;
    ViewportScalePolicy policy;
    if(!policy.configure({0.5f,1.f,1.f,1.f,0.1f,2}))return 3;
    ViewportScalePlan plan{};
    std::array<ViewportTiming,3> times{{{30,4,5},{10,9,5},{20,5,5}}};
    if(!policy.update(layout,times,plan)||!policy.update(layout,times,plan))return 4;
    if(plan.count!=3||plan.views[0].player_id!=10||
       std::fabs(plan.views[0].scale-0.9f)>1e-5f||
       plan.views[1].scale!=1||plan.views[2].scale!=1)return 5;
    if(!roster.leave(20)||!roster.local_viewports(1921,1081,TwoPlayerLayout::Stacked,layout))return 6;
    std::array<ViewportTiming,2> reflow{{{30,5,5},{10,5,5}}};
    if(!policy.update(layout,reflow,plan)||plan.views[1].player_id!=30||
       std::fabs(plan.views[0].scale-0.9f)>1e-5f)return 7;
    reflow[1].measured_gpu_ms=std::numeric_limits<float>::quiet_NaN();
    if(policy.update(layout,reflow,plan)||std::fabs(plan.views[0].scale-0.9f)>1e-5f)return 8;
    reflow[1].measured_gpu_ms=2;
    for(int i=0;i<20;++i)if(!policy.update(layout,reflow,plan))return 9;
    if(plan.views[0].scale!=1)return 10;
    reflow[1].measured_gpu_ms=100;
    for(int i=0;i<30;++i)if(!policy.update(layout,reflow,plan))return 11;
    if(plan.views[0].scale!=0.5f)return 12;
    reflow[0].player_id=10;
    if(policy.update(layout,reflow,plan))return 13;
    reflow[0].player_id=30;
    if(policy.configure({0.9f,0.5f,1.f,1.f,0.1f,2}))return 14;
    reflow[1].measured_gpu_ms=5;
    if(!policy.update(layout,reflow,plan)||plan.views[0].scale!=0.5f)return 15;
    reflow[1].budget_ms=0;
    if(policy.update(layout,reflow,plan)||plan.views[0].scale!=0.5f)return 16;
    reflow[1].budget_ms=5;
    if(policy.update(layout,std::span<const ViewportTiming>(reflow.data(),1),plan))return 17;
    if(!policy.configure({0.5f,1.f,1.f,0.2f,0.1f,3}))return 18;
    reflow[1].measured_gpu_ms=5;
    if(!policy.update(layout,reflow,plan))return 19;
    reflow[1].measured_gpu_ms=10;
    if(!policy.update(layout,reflow,plan)||plan.views[0].scale!=1)return 20;
    reflow[1].measured_gpu_ms=5;
    for(int i=0;i<10;++i)if(!policy.update(layout,reflow,plan))return 21;
    if(plan.views[0].scale!=1)return 22;
    LocalViewportLayout empty{};
    if(!policy.update(empty,{},plan)||plan.count!=0)return 23;
    if(!policy.update(layout,reflow,plan)||plan.views[0].scale!=1)return 24;
    std::cout<<"[PASS] FPS viewport scale policy\n";
    return 0;
}
