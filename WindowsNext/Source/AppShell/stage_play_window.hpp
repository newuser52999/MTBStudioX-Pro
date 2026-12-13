#pragma once
// The playable stage test level (stage::StagePlay), drawn with GDI in its own window.
#include <windows.h>
#pragma comment(lib,"msimg32.lib") // AlphaBlend, for the respawn fade
#include "../Core/stage_play.hpp"
#include "../Core/windows_gamepad.hpp"
#include <chrono>
#include <cmath>
#include <cwchar>

namespace mtb::app::stage_play_window {
using mtb::stage::ObjectKind;
using mtb::stage::StagePlay;

inline constexpr int view_width=640, view_height=360;
inline StagePlay game;
inline mtb::input::XInputDevices gamepads;
inline std::chrono::steady_clock::time_point last_tick;
inline bool restart_held=false;
inline HWND window_handle=nullptr;

inline void fill(HDC dc,double x,double y,double w,double h,COLORREF color){
    RECT r{LONG(std::lround(x)),LONG(std::lround(y)),LONG(std::lround(x+w)),LONG(std::lround(y+h))};
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void text(HDC dc,int x,int y,const wchar_t* value){
    TextOutW(dc,x,y,value,static_cast<int>(std::wcslen(value)));
}

inline void draw(HDC dc){
    const double camera=(std::min)((std::max)(game.player().x-view_width*.5,0.0),
                                   (std::max)(game.world_w()-view_width,0.0));
    fill(dc,0,0,view_width,view_height,RGB(24,28,44));
    for(const auto& o:game.stage().objects()){
        if(!o.enabled)continue;
        const auto& b=o.visual.bounds;
        const double x=b.x-camera;
        switch(o.kind){
            case ObjectKind::Static: fill(dc,x,b.y,b.width,b.height,RGB(92,98,120)); break;
            case ObjectKind::Platform:
                // A lift shows the path it travels along.
                if(o.speed>0){
                    const double sx=(std::min)(o.start_x,o.end_x)-camera,sy=(std::min)(o.start_y,o.end_y);
                    const double ex=(std::max)(o.start_x,o.end_x)+b.width-camera,ey=(std::max)(o.start_y,o.end_y)+b.height;
                    fill(dc,sx,sy+(ey-sy)*.5-1,ex-sx,2,RGB(70,74,92));
                }
                fill(dc,x,b.y,b.width,b.height,o.speed>0?RGB(176,132,86):RGB(150,112,72));
                break;
            case ObjectKind::Destructible: fill(dc,x,b.y,b.width,b.height,o.health<50?RGB(150,90,50):RGB(190,130,60)); break;
            case ObjectKind::Door:{
                // The door slides up out of the way as it opens.
                const double open=b.height*o.door_progress;
                fill(dc,x,b.y,b.width,b.height-open,o.locked?RGB(170,60,60):RGB(70,150,90));
                break;
            }
            case ObjectKind::Hazard:
                for(double s=0;s<b.width;s+=12)fill(dc,x+s+3,b.y,6,b.height,RGB(220,60,60));
                break;
            case ObjectKind::Pickup:
                fill(dc,x,b.y,b.width,b.height,o.visual.id==StagePlay::key_id?RGB(120,220,255):RGB(250,210,70));
                break;
        }
    }
    // Checkpoint flags, and the test level's goal post.
    for(const auto& point:game.checkpoints()) {
        const bool saved=point.id==game.checkpoint();
        fill(dc,point.x-camera,point.y+24,3,44,RGB(200,200,200));
        fill(dc,point.x+3-camera,point.y+24,18,12,saved?RGB(90,210,110):RGB(130,130,140));
    }
    if(game.goal_x()>0) {
        fill(dc,game.goal_x()+12-camera,220,4,100,RGB(240,240,240));
        fill(dc,game.goal_x()+16-camera,220,30,20,RGB(90,210,110));
    }

    for(const auto& e:game.effects().all())fill(dc,e.x-camera-2,e.y-2,5,5,RGB(255,150,40));

    const auto& p=game.player();
    fill(dc,p.x-camera,p.y,StagePlay::player_width,StagePlay::player_height,RGB(235,235,245));
    fill(dc,p.x-camera+(game.facing()>0?15:3),p.y+9,6,6,RGB(30,30,50));

    // Health bar and status.
    fill(dc,10,10,154,14,RGB(60,60,70));
    fill(dc,12,12,1.5*game.health().current(),10,RGB(60,190,90));
    // Mana under the health bar, and a ring of light while the shield is up.
    fill(dc,10,26,154,8,RGB(40,44,70));
    fill(dc,12,27,1.5*game.mana(),6,RGB(90,140,240));
    if(game.shield_remaining()>0){
        const auto& q=game.player();
        HBRUSH none=static_cast<HBRUSH>(GetStockObject(NULL_BRUSH));
        HPEN ring=CreatePen(PS_SOLID,2,RGB(120,200,255));
        if(ring){
            const auto old_pen=SelectObject(dc,ring);const auto old_brush=SelectObject(dc,none);
            Ellipse(dc,int(q.x-camera)-10,int(q.y)-8,int(q.x-camera)+StagePlay::player_width+10,int(q.y)+StagePlay::player_height+8);
            SelectObject(dc,old_brush);SelectObject(dc,old_pen);DeleteObject(ring);
        }
    }
    wchar_t status[96]{};
    std::swprintf(status,96,L"Coins %u   Key %ls   Falls/deaths %u",game.coins(),
                  game.has_key()?L"yes":L"no",game.deaths());
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,RGB(235,235,245));
    text(dc,176,9,status);
    text(dc,10,338,L"A/D: move   Space: jump   J: attack   K: shield   L: heal   R: restart");
    if(game.won())text(dc,250,120,L"Level complete!  Press R to play again");
    // The respawn fade: black over the whole view, as dark as the stage says.
    const double fade=game.fade();
    if(fade>0){
        HDC black=CreateCompatibleDC(dc);
        HBITMAP pixel=black?CreateCompatibleBitmap(dc,1,1):nullptr;
        if(black&&pixel){
            const auto old=SelectObject(black,pixel);
            RECT one{0,0,1,1};FillRect(black,&one,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            BLENDFUNCTION blend{AC_SRC_OVER,0,static_cast<BYTE>(fade>=1?255:fade*255),0};
            AlphaBlend(dc,0,0,view_width,view_height,black,0,0,1,1,blend);
            SelectObject(black,old);
        }
        if(pixel)DeleteObject(pixel);
        if(black)DeleteDC(black);
    }
}

inline void paint(HWND window){
    PAINTSTRUCT ps{};
    HDC target=BeginPaint(window,&ps);
    RECT client{};
    GetClientRect(window,&client);
    HDC buffer=CreateCompatibleDC(target);
    HBITMAP bitmap=buffer?CreateCompatibleBitmap(target,view_width,view_height):nullptr;
    if(bitmap){
        HGDIOBJ previous=SelectObject(buffer,bitmap);
        draw(buffer);
        const double scale=(std::min)(double(client.right)/view_width,double(client.bottom)/view_height);
        const int w=static_cast<int>(view_width*scale),h=static_cast<int>(view_height*scale);
        const int x=(client.right-w)/2,y=(client.bottom-h)/2;
        HBRUSH black=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        RECT bars[4]={{0,0,client.right,y},{0,y+h,client.right,client.bottom},
                      {0,y,x,y+h},{x+w,y,client.right,y+h}};
        for(const auto& bar:bars)FillRect(target,&bar,black);
        SetStretchBltMode(target,COLORONCOLOR);
        StretchBlt(target,x,y,w,h,buffer,0,0,view_width,view_height,SRCCOPY);
        SelectObject(buffer,previous);
        DeleteObject(bitmap);
    }
    if(buffer)DeleteDC(buffer);
    EndPaint(window,&ps);
}

inline bool key(int code){return (GetAsyncKeyState(code)&0x8000)!=0;}

inline void tick(HWND window){
    const auto now=std::chrono::steady_clock::now();
    const double seconds=std::chrono::duration<double>(now-last_tick).count();
    last_tick=now;
    mtb::stage::PlayInput input;
    bool restart=false;
    if(GetForegroundWindow()==window){
        input.move=(key('D')||key(VK_RIGHT)?1.0:0.0)-(key('A')||key(VK_LEFT)?1.0:0.0);
        input.jump=key(VK_SPACE)||key('W')||key(VK_UP);
        input.attack=key('J');
        input.shield=key('K');
        input.heal=key('L');
        restart=key('R');
        const auto pad=gamepads.read(0);
        if(pad.connected){
            if(std::abs(pad.lx)>.25)input.move=pad.lx;
            if(pad.buttons&0x0004)input.move=-1;      // d-pad left
            if(pad.buttons&0x0008)input.move=1;       // d-pad right
            input.jump=input.jump||(pad.buttons&0x1000)!=0;   // A
            input.attack=input.attack||(pad.buttons&0x4000)!=0; // X
            input.shield=input.shield||(pad.buttons&0x0100)!=0; // left shoulder
            input.heal=input.heal||(pad.buttons&0x0200)!=0;     // right shoulder
            restart=restart||(pad.buttons&0x0010)!=0; // Start
        }
    }
    if(restart&&!restart_held&&!game.restart())return;
    restart_held=restart;
    if(!game.update(seconds,input))game.recover(); // the same stage, not the test level
    InvalidateRect(window,nullptr,FALSE);
}

inline LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM a,LPARAM b){
    switch(message){
        case WM_TIMER: tick(window); return 0;
        case WM_PAINT: paint(window); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_DESTROY: KillTimer(window,1); window_handle=nullptr; return 0;
    }
    return DefWindowProcW(window,message,a,b);
}

// Opens the playable test level, or brings the open one forward. It runs on the
// caller's message loop.
// Plays the stage from the project when one is given, otherwise the test level.
inline bool open(HINSTANCE instance,const mtb::stage::InteractiveStage* objects=nullptr,
                 const mtb::stage::StageCheckpointSystem* checkpoints=nullptr){
    if(window_handle){ShowWindow(window_handle,SW_RESTORE);SetForegroundWindow(window_handle);return true;}
    static bool registered=false;
    if(!registered){
        WNDCLASSW type{};
        type.lpfnWndProc=procedure;
        type.hInstance=instance;
        type.lpszClassName=L"MtbStagePlay";
        type.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        if(!RegisterClassW(&type))return false;
        registered=true;
    }
    const bool loaded=objects&&checkpoints&&game.load(*objects,*checkpoints);
    if(!loaded&&!game.reset())return false;
    RECT size{0,0,view_width*2,view_height*2};
    AdjustWindowRect(&size,WS_OVERLAPPEDWINDOW,FALSE);
    window_handle=CreateWindowExW(0,L"MtbStagePlay",L"MTB Stage Play",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,size.right-size.left,size.bottom-size.top,nullptr,nullptr,instance,nullptr);
    if(!window_handle)return false;
    last_tick=std::chrono::steady_clock::now();
    if(!SetTimer(window_handle,1,15,nullptr)){DestroyWindow(window_handle);return false;}
    ShowWindow(window_handle,SW_SHOW);
    return true;
}
} // namespace mtb::app::stage_play_window
