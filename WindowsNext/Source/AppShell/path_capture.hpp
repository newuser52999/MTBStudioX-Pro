#pragma once
#include "trace_scene.hpp"
#include <atomic>
#include <future>
#include <thread>
#include <stdexcept>

namespace mtb::trace {
// A frozen scene owns all input. Publish only complete passes. Sample counts
// and noise sequences are independent of the worker order and repaint rate.
class Capture {
    Scene scene;
    std::vector<uint> panorama;
    std::vector<float3> sum;
    std::vector<uint> display,back;
    std::atomic<bool> stop{false};
    std::future<bool> pending;
    uint passes=0;
    static uint hashSeed(uint i){
        i^=i>>16;i*=0x7feb352du;i^=i>>15;i*=0x846ca68bu;
        return (i^(i>>16))|1u;
    }
    bool sample(uint index){
        const auto& cam=scene.camera;
        const Kernel kernel(scene,panorama.data());
        std::atomic<uint> cursor{0};
        auto run=[&](){
            while(!stop.load()){
                const uint y=cursor.fetch_add(1);
                if(y>=cam.height)break;
                for(uint x=0;x<cam.width;++x){
                    const uint i=y*cam.width+x;
                    const uint seed=hashSeed(i+index*0x9e3779b9u);
                    const float jx=float(seed&65535u)/65536.f;
                    const float jy=float(seed>>16)/65536.f;
                    const auto radiance=kernel.shadeRay(float(x)+jx,float(y)+jy,hashSeed(seed));
                    sum[i]=sum[i]+radiance;
                    const auto c=sum[i]*(1.f/float(index+1));
                    back[i]=(kernel.encodeChannel(c.x)<<16)|(kernel.encodeChannel(c.y)<<8)|kernel.encodeChannel(c.z);
                }
            }
        };
        std::vector<std::future<void>> helpers;
        const uint threads=std::clamp(std::thread::hardware_concurrency(),1u,8u);
        for(uint i=1;i<threads;++i)
            helpers.push_back(std::async(std::launch::async|std::launch::deferred,run));
        run();
        for(auto& f:helpers)f.get();
        return !stop.load();
    }
public:
    static constexpr uint maximum=64;
    Capture(const Scene& s,const std::vector<uint>& sky):scene(s),panorama(sky){
        const auto& c=s.camera;
        if(!c.width||!c.height||c.width>3840||c.height>2160||
           std::size_t(c.skyWidth)*c.skyHeight>sky.size())throw std::invalid_argument("capture inputs");
        sum.resize(c.width*c.height,float3(0,0,0));
        back.resize(sum.size());
        display.resize(sum.size());
    }
    ~Capture(){
        stop.store(true);
        if(pending.valid())pending.wait();
    }
    void next(){
        if(passes<maximum && !pending.valid())
            pending=std::async(std::launch::async,[this,n=passes]{return sample(n);});
    }
    bool ready()const{
        return pending.valid() && pending.wait_for(std::chrono::seconds(0))==std::future_status::ready;
    }
    void finishPass(){
        if(pending.valid() && pending.get()){display.swap(back);++passes;}
    }
    uint count()const{return passes;}
    const std::vector<uint>& image()const{return display;}
};
}
