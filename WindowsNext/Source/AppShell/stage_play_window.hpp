#pragma once
// The playable stage test level (stage::StagePlay), drawn with GDI in its own window.
#include <windows.h>
#pragma comment(lib,"msimg32.lib") // AlphaBlend, for the respawn fade
#include "../Core/stage_play.hpp"
#include "../Core/play_input_map.hpp"
#include "../Core/windows_gamepad.hpp"
#include "play_camera.hpp"
#include "blueprint_play.hpp"
#include "../Core/utf8_text_file.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <functional>
#include <string>

namespace mtb::app::stage_play_window {
using mtb::stage::ObjectKind;
using mtb::stage::StagePlay;

inline constexpr int view_width=640, view_height=360;
inline StagePlay game;
inline mtb::input::XInputDevices gamepads;
inline std::chrono::steady_clock::time_point last_tick;
inline bool restart_held=false;
inline mtb::play_input::ExitGesture exit_gesture; // Esc, or hold Back on the pad
inline HWND window_handle=nullptr;
inline play_camera::FollowCamera camera;
inline play_camera::Shake shake;
inline double play_seconds=0,hurt_flash=0,last_health=-1;
inline blueprint_play::Driver blueprint_driver;
inline blueprint_runtime::ProjectBlueprints blueprints; // the project's own graphs; idle in the test level

inline void fill(HDC dc,double x,double y,double w,double h,COLORREF color){
    RECT r{LONG(std::lround(x)),LONG(std::lround(y)),LONG(std::lround(x+w)),LONG(std::lround(y+h))};
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void text(HDC dc,int x,int y,const wchar_t* value){
    TextOutW(dc,x,y,value,static_cast<int>(std::wcslen(value)));
}
// Filled shapes with the DC brush and no outline.
template<class Draw>
inline void shape(HDC dc,COLORREF color,Draw&& draw_shape){
    SetDCBrushColor(dc,color);
    const auto old_brush=SelectObject(dc,GetStockObject(DC_BRUSH));
    const auto old_pen=SelectObject(dc,GetStockObject(NULL_PEN));
    draw_shape();
    SelectObject(dc,old_pen);SelectObject(dc,old_brush);
}
inline void ellipse(HDC dc,double x,double y,double w,double h,COLORREF color){
    shape(dc,color,[&]{Ellipse(dc,int(std::lround(x)),int(std::lround(y)),int(std::lround(x+w))+1,int(std::lround(y+h))+1);});
}
inline COLORREF shade(COLORREF c,double f){
    auto ch=[f](int v){return BYTE(std::clamp(int(v*f),0,255));};
    return RGB(ch(GetRValue(c)),ch(GetGValue(c)),ch(GetBValue(c)));
}
// A solid block: body, a lit top edge and a darker base, so ground reads as ground.
inline void block(HDC dc,double x,double y,double w,double h,COLORREF color){
    fill(dc,x,y,w,h,color);
    fill(dc,x,y,w,(std::min)(3.0,h),shade(color,1.35));
    if(h>8)fill(dc,x,y+h-3,w,3,shade(color,.7));
}

// Sky, stars and two ranges of hills, each moving slower than the stage.
inline void backdrop(HDC dc,double cx,double cy){
    TRIVERTEX corners[2]={{0,0,0x1200,0x1600,0x2800,0xff00},{view_width,view_height,0x3000,0x2600,0x4800,0xff00}};
    GRADIENT_RECT rect{0,1};
    GradientFill(dc,corners,2,&rect,1,GRADIENT_FILL_RECT_V);
    for(unsigned i=0;i<60;++i){
        const double sx=std::fmod(i*97.0+i*i*13.0-cx*.08,double(view_width)+40);
        const double sy=std::fmod(i*41.0+i*i*7.0,view_height*.55)-cy*.04;
        const double x=sx<0?sx+view_width+40:sx;
        const BYTE b=BYTE(150+(i*37)%100);
        fill(dc,x-20,sy,i%5?1:2,i%5?1:2,RGB(b,b,BYTE((std::min)(255,b+20))));
    }
    auto range=[&](double parallax,double base,double height,double wave,COLORREF color){
        const double offset=cx*parallax;
        for(int x=0;x<view_width;x+=6){
            const double wx=(x+offset)/wave;
            const double top=base-cy*parallax*.5-height*(.55+.3*std::sin(wx)+.15*std::sin(wx*2.7+1.3));
            fill(dc,x,top,6,view_height-top,color);
        }
    };
    range(.2,250,90,140,RGB(40,38,66));
    range(.45,300,70,90,RGB(32,30,52));
}

// Follows the player; once a tick, so a repaint does not move the camera.
inline void follow_player(double seconds){
    const auto& p=game.player();
    // The stage's extent: its width and height, and any pickups or start points
    // placed above the top edge.
    play_camera::World world{0,0,game.world_w(),game.world_h()};
    for(const auto& o:game.stage().objects())
        if(o.kind!=ObjectKind::Static)world.top=(std::min)(world.top,o.visual.bounds.y-60);
    for(const auto& point:game.checkpoints())world.top=(std::min)(world.top,point.y-60);
    world.top=(std::max)(world.top,-4000.0);
    camera.update(p.x,p.y,StagePlay::player_width,StagePlay::player_height,game.facing(),seconds,
                  {double(view_width),double(view_height)},world);
}

inline void draw(HDC dc){
    const auto& p=game.player();
    if(!camera.placed())follow_player(0);
    const double cx=camera.x()+shake.offset_x(),cy=camera.y()+shake.offset_y();

    backdrop(dc,cx,cy);
    for(const auto& o:game.stage().objects()){
        if(!o.enabled)continue;
        const auto& b=o.visual.bounds;
        const double x=b.x-cx,y=b.y-cy;
        if(x>view_width||x+b.width<0||y>view_height||y+b.height<0)continue;
        switch(o.kind){
            case ObjectKind::Static: block(dc,x,y,b.width,b.height,RGB(84,92,118)); break;
            case ObjectKind::Platform:
                // A lift shows the path it travels along.
                if(o.speed>0){
                    const double sx=(std::min)(o.start_x,o.end_x)-cx,sy=(std::min)(o.start_y,o.end_y)-cy;
                    const double ex=(std::max)(o.start_x,o.end_x)+b.width-cx,ey=(std::max)(o.start_y,o.end_y)+b.height-cy;
                    fill(dc,sx,sy+(ey-sy)*.5-1,ex-sx,2,RGB(70,74,92));
                }
                block(dc,x,y,b.width,b.height,o.speed>0?RGB(176,132,86):RGB(150,112,72));
                break;
            case ObjectKind::Destructible:{
                const COLORREF crate=o.health<50?RGB(150,90,50):RGB(190,130,60);
                block(dc,x,y,b.width,b.height,crate);
                // Planks, and a crack once it is weak.
                fill(dc,x+2,y+b.height*.5-1,b.width-4,2,shade(crate,.7));
                if(o.health<50)fill(dc,x+b.width*.5-1,y+3,2,b.height-6,RGB(60,36,20));
                break;
            }
            case ObjectKind::Door:{
                // The door slides up out of the way as it opens.
                const double open=b.height*o.door_progress;
                const COLORREF door=o.locked?RGB(170,60,60):RGB(70,150,90);
                block(dc,x,y,b.width,b.height-open,door);
                if(o.locked&&b.height-open>24)ellipse(dc,x+b.width*.5-4,y+b.height*.5-4,8,8,RGB(250,220,90));
                break;
            }
            case ObjectKind::Hazard:
                // Spikes, pulsing while they are live.
                for(double s=0;s<b.width;s+=12){
                    const double sw=(std::min)(12.0,b.width-s);
                    const BYTE red=BYTE(190+50*std::sin(play_seconds*6+s*.1));
                    shape(dc,RGB(red,60,60),[&]{
                        POINT spike[3]={{LONG(x+s),LONG(y+b.height)},{LONG(x+s+sw*.5),LONG(y)},{LONG(x+s+sw),LONG(y+b.height)}};
                        Polygon(dc,spike,3);
                    });
                }
                break;
            case ObjectKind::Pickup:{
                const double lift=play_camera::bob(play_seconds,o.visual.id);
                if(o.visual.id==StagePlay::key_id){
                    ellipse(dc,x,y+lift,b.width*.6,b.height*.6,RGB(120,220,255));
                    fill(dc,x+b.width*.5,y+lift+b.height*.25,b.width*.5,3,RGB(120,220,255));
                }else{
                    ellipse(dc,x,y+lift,b.width,b.height,RGB(250,210,70));
                    ellipse(dc,x+b.width*.3,y+lift+b.height*.2,b.width*.25,b.height*.35,RGB(255,245,180));
                }
                break;
            }
        }
    }
    // Checkpoint flags, and the test level's goal post.
    for(const auto& point:game.checkpoints()) {
        const bool saved=point.id==game.checkpoint();
        fill(dc,point.x-cx,point.y+24-cy,3,44,RGB(200,200,200));
        const double wave=saved?std::sin(play_seconds*5)*2:0;
        fill(dc,point.x+3-cx,point.y+24-cy+wave,18,12,saved?RGB(90,210,110):RGB(130,130,140));
    }
    if(game.goal_x()>0) {
        fill(dc,game.goal_x()+12-cx,220-cy,4,100,RGB(240,240,240));
        fill(dc,game.goal_x()+16-cx,220-cy+std::sin(play_seconds*4)*2,30,20,RGB(90,210,110));
    }

    for(const auto& e:game.effects().all())ellipse(dc,e.x-cx-3,e.y-cy-3,6,6,RGB(255,150,40));

    // The player blinks while briefly safe after a hit.
    const bool blink=game.health().invulnerability_remaining()>0&&std::fmod(play_seconds,.16)<.08;
    if(!blink){
        const double px=p.x-cx,py=p.y-cy;
        ellipse(dc,px-2,py+StagePlay::player_height-3,StagePlay::player_width+4,6,RGB(10,10,18)); // shadow
        const COLORREF body=hurt_flash>0?RGB(255,140,140):RGB(235,235,245);
        fill(dc,px,py,StagePlay::player_width,StagePlay::player_height,shade(body,.75));
        fill(dc,px+1,py+1,StagePlay::player_width-2,StagePlay::player_height-2,body);
        fill(dc,px+(game.facing()>0?15:3),py+9,6,6,RGB(30,30,50));
    }

    // Health and mana in a panel, with numbers.
    fill(dc,6,6,430,32,RGB(16,18,30));
    fill(dc,10,10,154,14,RGB(60,60,70));
    const double hp=game.health().current(),hp_max=(std::max)(1.0,game.health().maximum());
    fill(dc,12,12,150*hp/hp_max,10,hp/hp_max<.3?RGB(220,70,60):RGB(60,190,90));
    // Mana under the health bar, and a ring of light while the shield is up.
    fill(dc,10,26,154,8,RGB(40,44,70));
    fill(dc,12,27,1.5*game.mana(),6,RGB(90,140,240));
    if(game.shield_remaining()>0){
        HBRUSH none=static_cast<HBRUSH>(GetStockObject(NULL_BRUSH));
        HPEN ring=CreatePen(PS_SOLID,2,RGB(120,200,255));
        if(ring){
            const auto old_pen=SelectObject(dc,ring);const auto old_brush=SelectObject(dc,none);
            const int rx=int(p.x-cx),ry=int(p.y-cy);
            Ellipse(dc,rx-10,ry-8,rx+StagePlay::player_width+10,ry+StagePlay::player_height+8);
            SelectObject(dc,old_brush);SelectObject(dc,old_pen);DeleteObject(ring);
        }
    }
    wchar_t status[128]{};
    std::swprintf(status,128,L"HP %d   Coins %u   Key %ls   Falls %u",int(std::lround(hp)),game.coins(),
                  game.has_key()?L"yes":L"no",game.deaths());
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,RGB(235,235,245));
    text(dc,172,15,status);
    SetTextColor(dc,RGB(170,170,190));
    text(dc,10,338,L"A/D: move   Space: jump   J: attack   K: shield   L: heal   R: restart   Esc: close");
    // What the project's Blueprints last printed, or the newest problem (red).
    if(const auto line=blueprint_runtime::status_line(blueprints);!line.empty()){
        auto shown=mtb::text::utf8_to_wide(line);
        if(shown.size()>80){shown.resize(79);shown+=L'\u2026';}
        fill(dc,6,314,628,20,RGB(16,18,30));
        SetTextColor(dc,blueprints.problems().empty()?RGB(190,205,255):RGB(255,140,130));
        text(dc,10,316,shown.c_str());
    }
    if(game.won()){
        fill(dc,170,108,300,40,RGB(16,18,30));
        SetTextColor(dc,RGB(120,240,150));
        text(dc,190,120,L"Level complete!  Press R to play again");
    }
    // A red edge for a moment after a hit.
    if(hurt_flash>0){
        const COLORREF red=RGB(200,30,30);const double t=4*hurt_flash/.25;
        fill(dc,0,0,view_width,t,red);fill(dc,0,view_height-t,view_width,t,red);
        fill(dc,0,0,t,view_height,red);fill(dc,view_width-t,0,t,view_height,red);
    }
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
    mtb::play_input::PlatformerFrame input_frame;
    mtb::input::GamepadState pad{};
    const bool front=GetForegroundWindow()==window;
    if(front){pad=gamepads.read(0);input_frame=mtb::play_input::platformer(key,pad);}
    const auto now_ms=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count());
    if(exit_gesture.update([&](int code){return front&&key(code);},pad,now_ms)){DestroyWindow(window);return;}
    const auto& input=input_frame.input;
    const bool restart=input_frame.restart;
    const bool restarting=restart&&!restart_held;
    if(restarting&&!game.restart())return;
    restart_held=restart;
    if(restarting){camera.reset();last_health=-1;blueprint_driver.reset();if(blueprints.running())blueprints.restart();}
    // The graphs see this frame's stage first, then move the player with it.
    blueprints.tick();
    if(!game.update(seconds,blueprint_driver.apply(input,blueprints.take_commands()))){game.recover();camera.reset();last_health=-1;} // the same stage, not the test level
    // Feel: a shake and a red edge when hurt, time for things that bob and pulse.
    const double frame=std::clamp(seconds,0.0,.25);
    play_seconds+=frame;follow_player(frame);
    shake.advance(frame);hurt_flash=(std::max)(0.0,hurt_flash-frame);
    const double health=game.health().current();
    if(last_health>=0&&health<last_health-0.5){shake.start(6,.25);hurt_flash=.25;}
    last_health=health;
    InvalidateRect(window,nullptr,FALSE);
}

inline LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM a,LPARAM b){
    switch(message){
        case WM_TIMER: tick(window); return 0;
        case WM_PAINT: paint(window); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_DESTROY: KillTimer(window,1); window_handle=nullptr; blueprints.stop(); return 0;
    }
    return DefWindowProcW(window,message,a,b);
}

// Opens the playable test level, or brings the open one forward. It runs on the
// caller's message loop.
// Plays the stage from the project when one is given, otherwise the test level.
// The project's Blueprints (project_folder/Blueprints) run with its own stage only.
inline bool open(HINSTANCE instance,const mtb::stage::InteractiveStage* objects=nullptr,
                 const mtb::stage::StageCheckpointSystem* checkpoints=nullptr,
                 const std::filesystem::path& project_folder={},const blueprint_native::MovieInfo& movie={},
                 std::function<bool(const std::string&)> allow_native={}){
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
    exit_gesture.reset();
    camera.reset();last_health=-1;hurt_flash=0;
    if(!SetTimer(window_handle,1,15,nullptr)){DestroyWindow(window_handle);return false;}
    blueprint_driver.reset();
    if(loaded&&!project_folder.empty())blueprints.start(project_folder,{
        [](blueprint_native::GameState& s){s=blueprint_play::read(game);return true;},
        [movie](blueprint_native::MovieInfo& m){m=movie;return true;},std::move(allow_native)});
    if(const auto compiled=blueprints.compiled_count())
        SetWindowTextW(window_handle,(L"MTB Stage Play - "+std::to_wstring(compiled)+(compiled==1?L" compiled Blueprint":L" compiled Blueprints")).c_str());
    ShowWindow(window_handle,SW_SHOW);
    return true;
}
} // namespace mtb::app::stage_play_window
