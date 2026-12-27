#pragma once
#include "trace_scene.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <future>
#include <thread>
#include <array>

namespace mtb::studio {
// Each destination pixel covers exactly 6x6 master samples. Write the master
// in top-down bands, so the export never holds a 12K framebuffer in RAM.
class Master {
    using Pixel=trace::uint;
    using Path=std::filesystem::path;
    std::atomic<bool> cancelled{false};
    std::atomic<unsigned> progress{0};
    std::future<bool> task;
    Path folder_;
    static void header(std::ofstream& out,unsigned width,unsigned height){
        auto word=[&](unsigned n,int bytes=4){
            for(int i=0;i<bytes;++i)out.put(char((n>>(8*i))&255));
        };
        out.write("BM",2);word(54+4*width*height);word(0);word(54);
        word(40);word(width);word(0u-height);word(1,2);word(32,2);
        word(0);word(4*width*height);word(3780);word(3780);word(0);word(0);
    }
    bool write(trace::Scene& scene,const std::vector<Pixel>& sky,unsigned w,unsigned h){
        const unsigned W=w*6,H=h*6;
        auto& c=scene.camera;
        if(!c.width||!c.height||c.width*h!=c.height*w || std::size_t(c.skyWidth)*c.skyHeight>sky.size())return false;
        float ratio=float(W)/c.width;
        c.width=W;c.height=H;c.focal*=ratio;c.horizon*=ratio;
        c.lampX*=ratio;c.lampY*=ratio;c.lampZ*=ratio;
        c.samples=1;
        trace::Kernel kernel(scene,sky.data());
        std::ofstream big(folder_/"Master.bmp",std::ios::binary);
        std::ofstream playback(folder_/"Playback.bmp",std::ios::binary);
        if(!big||!playback)return false;
        header(big,W,H);header(playback,w,h);
        constexpr unsigned lines=6;
        std::vector<Pixel> source(W*6*lines),dest(w*lines);
        const unsigned threads=std::clamp(std::thread::hardware_concurrency(),1u,8u);
        for(unsigned first=0;first<h;first+=lines){
            const auto rows=std::min(lines,h-first);
            std::atomic<unsigned> next{0};
            auto worker=[&](){
                while(!cancelled.load()){
                    const auto chunk=next.fetch_add(1)*32;
                    if(chunk>=w*rows)return;
                    for(unsigned i=chunk;i<std::min(chunk+32,w*rows);++i){
                        unsigned x=i%w,y=i/w;
                        trace::float3 sum(0,0,0);
                        for(unsigned dy=0;dy<6;++dy)for(unsigned dx=0;dx<6;++dx){
                            auto v=kernel.renderPixel(6*x+dx,6*(first+y)+dy);
                            source[(6*y+dy)*W+6*x+dx]=v;
                            sum=sum+kernel.unpackRGB(v);
                        }
                        auto encode=[](float v){return unsigned(std::sqrt(v/36.f)*255.f+.5f);};
                        dest[i]=(encode(sum.x)<<16)|(encode(sum.y)<<8)|encode(sum.z);
                    }
                }
            };
            std::vector<std::future<void>> helpers;
            for(unsigned i=1;i<threads;++i)helpers.push_back(std::async(std::launch::async,worker));
            worker();
            for(auto& f:helpers)f.get();
            if(cancelled.load())return false;
            big.write(reinterpret_cast<const char*>(source.data()),W*4*rows*6);
            playback.write(reinterpret_cast<const char*>(dest.data()),w*4*rows);
            if(!big||!playback)return false;
            progress.store((first+rows)*100/h);
        }
        big.close();playback.close();
        return big&&playback;
    }
public:
    ~Master(){cancel();}
    void cancel(){
        cancelled.store(true);
        if(task.valid()){try{(void)task.get();}catch(...){}}
    }
    bool active()const{return task.valid();}
    unsigned percent()const{return progress.load();}
    bool ready()const{return task.valid()&&task.wait_for(std::chrono::seconds(0))==std::future_status::ready;}
    bool finish(){return task.valid()&&task.get();}
    const Path& folder()const{return folder_;}
    bool start(const trace::Scene& scene,const std::vector<Pixel>& sky,const Path& dir,unsigned w=1920,unsigned h=1080){
        if(active()||!w||!h||w>1920||h>1080)return false;
        progress.store(0);cancelled.store(false);
        folder_=dir;
        task=std::async(std::launch::async,[this,s=scene,pixels=sky,w,h]()mutable{
            std::error_code ec;
            if(!std::filesystem::create_directory(folder_,ec))return false;
            try{if(write(s,pixels,w,h))return true;}catch(...){}
            for(auto name:{"Master.bmp","Playback.bmp"})std::filesystem::remove(folder_/name,ec);
            std::filesystem::remove(folder_,ec);
            return false;
        });
        return true;
    }
};
}
