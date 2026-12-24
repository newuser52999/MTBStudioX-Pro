#pragma once
#include "../../../studio_pipeline/game_preview.hpp"
#include "alpine_renderer.hpp"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <string>

namespace mtb::shell {
inline bool load_alpine_sky(alpine::Sky& sky){
    using Microsoft::WRL::ComPtr;
    const auto exe=GetModuleHandleW(nullptr);
    const auto id=FindResourceW(exe,MAKEINTRESOURCEW(410),RT_RCDATA);
    if(!id)return false;
    auto* bytes=static_cast<BYTE*>(LockResource(LoadResource(exe,id)));
    const DWORD size=SizeofResource(exe,id);
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> image;
    ComPtr<IWICFormatConverter> bitmap;
    UINT w=0,h=0;
    if(!bytes || !size ||
       FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromMemory(bytes,size)) ||
       FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) ||
       FAILED(decoder->GetFrame(0,&image)) || FAILED(image->GetSize(&w,&h)) ||
       w<2 || h<2 || w>4096 || h>2048 || FAILED(factory->CreateFormatConverter(&bitmap)) ||
       FAILED(bitmap->Initialize(image.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,
                                 nullptr,0,WICBitmapPaletteTypeCustom)))return false;
    alpine::Sky loaded{int(w),int(h),{}};
    loaded.pixels.resize(w*h);
    if(FAILED(bitmap->CopyPixels(nullptr,w*4,w*h*4,reinterpret_cast<BYTE*>(loaded.pixels.data()))))return false;
    sky=std::move(loaded);
    return true;
}
class AlpineView {
    alpine::Renderer renderer_;
    alpine::Sky sky_;
    bool attempted_=false;
    int quality_=1;
public:
    bool overhead=false;
    bool skyLoaded()const{return sky_.valid();}
    void quality(){quality_=(quality_+1)%3;}
    int resolution()const{return quality_==2?3840:quality_==1?1920:1280;}
    void draw(HDC dc,int w,int h,const preview::Session& game){
        if(!attempted_){load_alpine_sky(sky_);attempted_=true;}
        const int width=resolution(),height=width*9/16;
        const auto& race=game.race;
        const auto& frame=renderer_.render(race,sky_,width,height);
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        SetStretchBltMode(dc,HALFTONE);
        SetBrushOrgEx(dc,0,0,nullptr);
        StretchDIBits(dc,0,0,w,h,0,0,width,height,frame.data(),&info,DIB_RGB_COLORS,SRCCOPY);
        const auto& player=race.cars[0];
        const double scale=std::min(w/1280.,h/720.);
        const auto px=[&](double x){return int(x*scale);};
        const auto rect=[&](int x,int y,int dx,int dy,COLORREF color){
            RECT r{px(x),px(y),px(x+dx),px(y+dy)};
            SetDCBrushColor(dc,color);
            FillRect(dc,&r,reinterpret_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        };
        const auto text=[&](int x,int y,int size,const std::wstring& value,COLORREF color){
            auto font=CreateFontW(-px(size),0,0,0,size>=24?FW_HEAVY:FW_SEMIBOLD,
                size>=24,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
                DEFAULT_PITCH,L"Segoe UI");
            const auto old=SelectObject(dc,font);
            SetTextColor(dc,color);
            TextOutW(dc,px(x),px(y),value.c_str(),int(value.size()));
            SelectObject(dc,old);
            DeleteObject(font);
        };
        constexpr COLORREF black=RGB(13,21,29),gray=RGB(184,201,214),white=RGB(250,252,255),
            teal=RGB(67,247,216),amber=RGB(255,189,71),pink=RGB(255,100,129);
        const COLORREF colors[]{teal,amber,pink};
        rect(24,24,235,55,black);rect(24,24,5,55,teal);
        text(42,32,31,L"P"+std::to_wstring(race.place(0))+L" / 3",white);
        text(146,32,14,L"ALPINE",teal);text(146,50,15,L"SPRINT  120 m",gray);
        rect(988,24,268,55,black);
        text(1004,31,16,game.custom?L"TRAINED AI":L"BUNDLED AI",gray);
        text(1004,52,14,std::to_wstring(height)+L"p    /    "+(race.assist?L"ASSIST":L"MANUAL"),teal);
        text(1164,34,27,std::to_wstring(game.ticks/120)+L"."+std::to_wstring((game.ticks%120)*10/120)+L"s",white);
        for(int i=1;i<=2;++i){
            const auto& driver=race.cars[i];
            const int y=86+(i-1)*29;
            rect(24,y,235,27,black);
            text(39,y+3,16,L"RIVAL "+std::to_wstring(i),colors[i]);
            const auto status=driver.finish<0?L"DNF":driver.finish?L"FINISHED":driver.flash?L"CONTACT":
                driver.braking?L"BRAKING":driver.passing>=0?
                (driver.line>race.cars[driver.passing].offset()?L"PASS RIGHT":L"PASS LEFT"):L"RACING";
            text(133,y+3,16,status,white);
        }
        rect(24,600,259,66,black);
        text(40,606,44,std::to_wstring(int(player.body.speed*3.6+.5)),white);
        text(118,624,15,L"KM/H",teal);
        text(177,611,15,L"PASS   "+std::to_wstring(player.passes),white);
        text(177,634,15,L"HITS    "+std::to_wstring(player.contacts),gray);
        if(player.flash||player.edge){
            rect(530,523,220,38,black);
            text(566,528,21,player.flash?L"CAR CONTACT":L"RAIL CONTACT",amber);
        }
        rect(0,678,1280,42,black);rect(0,675,1280,3,gray);
        for(int i=2;i>=0;--i){
            const int x=int(std::clamp(race.cars[i].body.x/preview::Race::length,0.,1.)*1268);
            rect(x,671,12,9,colors[i]);
        }
        text(25,688,16,L"P   Play / pause       Arrows   Drive       A   Assist       C   Camera       Q   Quality       F11   Fullscreen",gray);
        text(948,688,16,L"R   Restart       N   Layout       Esc   Exit",white);
        if(game.paused || game.finished() || player.finish){
            rect(480,197,320,51,black);rect(480,197,5,51,teal);
            const auto label=player.finish<0?L"TIME EXPIRED":player.finish>0?L"FINISH    /    P"+
                std::to_wstring(race.place(0)):L"PAUSED    /    PRESS P";
            text(524,206,25,label,white);
        }
    }
};
} // namespace mtb::shell
