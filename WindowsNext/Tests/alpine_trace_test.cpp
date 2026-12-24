#include "../Source/AppShell/alpine_renderer.hpp"
#include "../Source/AppShell/path_capture.hpp"
#ifdef _WIN32
#include "../Source/AppShell/trace_compute.hpp"
#endif
#include <iostream>

int main(){
    using namespace mtb;
    trace::Scene boxes;
    for(int x=10;x>=1;--x)
        boxes.add({float(x),-1,-1},{float(x),1,-1},{float(x),0,1},0xffffff,trace::Paint);
    boxes.build();
    trace::Kernel k(boxes,nullptr);
    auto hit=k.shoot({0,0,0},{1,0,0},20,false);
    if(hit.id==0xffffffffu || hit.t!=1.f)return 1;
    if(k.shoot({0,0,0},{1,0,0},.8f,true).id!=0xffffffffu)return 2;
    if(k.shoot({0,5,0},{1,0,0},80,true).id!=0xffffffffu)return 3;
    if(k.shoot({2.5f,0,0},{-1,0,0},80,false).t!=.5f)return 4;
    if(k.bounce({0,0,0},{1,0,0}).x<.9f)return 5;

    const lab::Episode episode(lab::Task::Racing,lab::demo_seed);
    preview::Race race(episode.race);
    const auto initial=race.cars[0].body.x;
    const alpine::Sky sky{2,2,{0x658abc,0x495cee,0xbaba99,0xf7c884}};
    alpine::Renderer renderer;
    auto image=renderer.traceFrame(race,sky,320,180);
    if(image.size()!=57600||image!=renderer.traceFrame(race,sky,320,180))return 6;
    const auto& scene=renderer.prepare(race,sky,320,180);
    trace::Capture capture(scene,sky.pixels);
    capture.next();capture.finishPass();
    const auto first=capture.image();
    if(first==image || capture.count()!=1)return 7;
    capture.next();capture.finishPass();
    if(capture.count()!=2 || capture.image()==first)return 8;
    trace::Capture repeat(scene,sky.pixels);
    repeat.next();repeat.finishPass();
    if(first!=repeat.image())return 9;
    repeat.next(); // destruction must join this task even after the scene changes
    if(race.cars[0].body.x!=initial)return 10;
#ifdef _WIN32
    trace::Compute gpu;
    if(!gpu.open(true))return 11;
    auto compare=[&](const alpine::Sky& env,int w,int h){
        auto reference=renderer.traceFrame(race,env,w,h);
        std::vector<alpine::Pixel> output;
        if(!gpu.run(renderer.prepare(race,env,w,h),env.pixels,output)||output.size()!=reference.size())return false;
        double delta=0;
        for(std::size_t i=0;i<output.size();++i)
            for(int shift:{0,8,16})
                delta+=std::abs(int((output[i]>>shift)&255)-int((reference[i]>>shift)&255));
        delta/=3.*output.size();
        std::cout<<"HLSL WARP vs CPU mean absolute channel difference "<<delta<<" / 255\n";
        return delta<3.;
    };
    if(!compare(sky,320,180)||!compare({},331,187)||!compare(sky,320,180))return 12;
#endif
    auto& car=race.cars[0];
    car.integrate({.9f,-1.f,0});
    if(car.spin<=0||car.steer<=0||car.pitch>=0||car.roll<=0||!car.brakeLights)return 13;
    for(int i=0;i<240;++i)car.integrate({0,0,0});
    if(std::abs(car.roll)>.0001||std::abs(car.pitch)>.0001||car.brakeLights)return 14;
    if(image==renderer.traceFrame(race,sky,320,180))return 15;
    std::cout<<"Triangle visibility, reflection, progressive capture and suspension checks passed\n";
}
