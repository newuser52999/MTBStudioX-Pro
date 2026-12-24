#pragma once
#include "alpine_view.hpp"
#include "stage_raster.hpp"

namespace mtb::shell {
class StudioSurface {
    alpine::Sky sky;
    studio::Raster raster;
    trace::Scene scene;
    std::unique_ptr<trace::Compute> gpu;
    std::unique_ptr<trace::Capture> capture;
    std::vector<trace::uint> pixels;
    bool tried=false,rays=false,photo=false,unavailable=false;
    unsigned width=960,age=0;
    trace::Camera lighting{};
public:
    MasterWindow master;
    void stopPhoto(){capture.reset();photo=false;}
    void close(){stopPhoto();master.cancel();age=0;}
    void togglePhoto(){photo=!photo;capture.reset();}
    void quality(){width=width==960?1280:width==1280?1920:width==1920?3840:960;capture.reset();age=0;}
    void toggleTrace(){stopPhoto();rays=!rays;unavailable=false;}
    void copy(HWND w){if(!copyCapture(w,capture.get(),int(width)))MessageBeep(MB_ICONWARNING);}
    bool refresh(HWND w){return master.poll(w)||(capture&&capture->ready());}
    std::wstring status()const{
        if(master.active())return master.progress();
        if(photo)return L"Path  "+std::to_wstring(capture?capture->count():0)+L"/64   B copy";
        return (rays?L"GPU rays  ":unavailable?L"GPU unavailable   /   Raster  ":L"Raster  ")+
            std::to_wstring(width*9/16)+L"p";
    }
    void prepare(studio::Mode mode,const sparring::Bout* bout,const studio::World& world,
                 const preview::Session* nav,bool high){
        if(!tried){load_alpine_sky(sky);tried=true;}
        const bool probe=high||lighting.stage!=unsigned(mode)+1||age%24==0;
        studio::compose(scene,mode,bout,world,nav,width,width*9/16,sky.width,sky.height,high,probe||rays);
        auto& c=scene.camera;
        if(probe){
            trace::illuminate(scene,sky.pixels.data(),{0,c.eyeY,mode==studio::Mode::Platformer?3.f:1.72f});
            lighting=c;
        }else{
            c.upper=lighting.upper;c.lower=lighting.lower;c.probeWeight=lighting.probeWeight;
        }
        ++age;
    }
    void save(HWND w,studio::Mode mode,const sparring::Bout* bout,const studio::World& world,const preview::Session* nav){
        try{
            stopPhoto();prepare(mode,bout,world,nav,true);
            master.start(scene,sky.pixels);
        }catch(...){MessageBoxW(w,L"Cannot start 12K export. Check Pictures access.",L"MTBStudioX Pro",MB_OK);}
    }
    void draw(HDC dc,int w,int h,studio::Mode mode,const sparring::Bout* bout,
              const studio::World& world,const preview::Session* nav){
        if(!capture){
            prepare(mode,bout,world,nav,photo||rays);
            if(photo)capture=std::make_unique<trace::Capture>(scene,sky.pixels);
            if(!photo&&rays){
                if(!gpu){
                    gpu=std::make_unique<trace::Compute>();
                    if(!gpu->open())gpu.reset();
                }
                if(!gpu||!gpu->run(scene,sky.pixels,pixels)){
                    gpu.reset();rays=false;unavailable=true;
                }
            }
            if(photo||!rays)raster.draw(scene,sky.pixels.data(),pixels);
        }
        if(capture){
            if(capture->ready())capture->finishPass();
            capture->next();
        }
        const auto& image=capture&&capture->count()?capture->image():pixels;
        BITMAPINFO info{};
        auto& header=info.bmiHeader;
        header.biSize=sizeof(header);header.biWidth=width;header.biHeight=-int(width*9/16);
        header.biPlanes=1;header.biBitCount=32;header.biCompression=BI_RGB;
        SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
        StretchDIBits(dc,0,0,w,h,0,0,width,width*9/16,image.data(),&info,DIB_RGB_COLORS,SRCCOPY);
    }
};
}
