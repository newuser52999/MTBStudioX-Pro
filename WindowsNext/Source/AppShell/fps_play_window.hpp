#pragma once
// The FPS Engine test level (fps::FpsPlay) seen in first person and drawn with
// GDI in its own window: one ray per two-pixel column through the level grid,
// sprites for drones and pickups behind a depth buffer, a minimap and a HUD.
#include <windows.h>
#include "../Core/fps_play.hpp"
#include "../Core/play_input_map.hpp"
#include "../Core/windows_gamepad.hpp"
#include "play_window_view.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <string>
#include <vector>

namespace mtb::app::fps_play_window {
using mtb::fps::FpsPlay;
inline constexpr int view_width=640,view_height=440,scene_height=400,column=2;
inline constexpr double wall_height=3.0;
inline FpsPlay game;
inline mtb::input::XInputDevices gamepads;
inline std::chrono::steady_clock::time_point last_tick;
inline mtb::play_input::Edge restart;
inline mtb::play_input::ExitGesture exit_gesture; // Esc, or hold Back on the pad
inline HWND window_handle=nullptr;
inline POINT mouse_anchor{};
inline bool mouse_looking=false;

inline void fill(HDC dc,int l,int t,int r,int b,COLORREF colour){
 if(r<=l||b<=t)return;
 RECT box{l,t,r,b};
 SetDCBrushColor(dc,colour);
 FillRect(dc,&box,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void text(HDC dc,int x,int y,const std::wstring& value,COLORREF colour=RGB(226,235,247)){
 SetTextColor(dc,colour);
 TextOutW(dc,x,y,value.c_str(),static_cast<int>(value.size()));
}
inline COLORREF shade(COLORREF c,double light){
 light=std::clamp(light,0.15,1.0);
 return RGB(int(GetRValue(c)*light),int(GetGValue(c)*light),int(GetBValue(c)*light));
}

// Camera basis on the floor plane: forward (sin yaw, cos yaw), right (cos, -sin).
struct View { double x,z,eye,fx,fz,rx,rz,focal,horizon; };
inline View view(){
 const auto& p=game.player();
 const double yaw=mtb::fps::radians(p.controller.yaw_degrees);
 const double pitch=mtb::fps::radians(p.controller.pitch_degrees);
 View v{};
 v.x=p.body.foot_position.x;v.z=p.body.foot_position.z;
 v.eye=p.body.foot_position.y+game.tuning().eye_height;
 v.fx=std::sin(yaw);v.fz=std::cos(yaw);v.rx=std::cos(yaw);v.rz=-std::sin(yaw);
 v.focal=(view_width/2.0)/std::tan(mtb::fps::radians(game.tuning().fov_degrees)/2);
 v.horizon=scene_height/2.0+std::tan(pitch)*v.focal;
 return v;
}

// A floor-standing sprite: centre (x,z), radius and height in metres, with its
// bottom lifted by base metres. Columns behind a nearer wall are skipped.
inline void sprite(HDC dc,const View& v,const std::array<double,view_width/column>& depth,
                   double x,double z,double radius,double base,double height,COLORREF colour){
 const double dx=x-v.x,dz=z-v.z;
 const double ahead=dx*v.fx+dz*v.fz;
 if(ahead<0.2)return;
 const double side=dx*v.rx+dz*v.rz;
 const double centre=view_width/2.0+v.focal*side/ahead;
 const double half=v.focal*radius/ahead;
 const int top=int(v.horizon-v.focal*(base+height-v.eye)/ahead);
 const int bottom=int(v.horizon-v.focal*(base-v.eye)/ahead);
 const COLORREF lit=shade(colour,1.2-ahead/24);
 for(int col=(std::max)(0,int((centre-half)/column));col<=(std::min)(view_width/column-1,int((centre+half)/column));++col){
  if(depth[static_cast<std::size_t>(col)]<ahead)continue;
  fill(dc,col*column,(std::max)(0,top),col*column+column,(std::min)(scene_height,bottom),lit);
 }
}

inline void draw(HDC dc){
 const View v=view();
 // Ceiling and floor.
 const int horizon=std::clamp(int(v.horizon),0,scene_height);
 fill(dc,0,0,view_width,horizon,RGB(24,28,40));
 fill(dc,0,horizon,view_width,scene_height,RGB(46,44,52));
 // Walls, one ray per column.
 std::array<double,view_width/column> depth{};
 const double half_fov=std::tan(mtb::fps::radians(game.tuning().fov_degrees)/2);
 for(int col=0;col<view_width/column;++col){
  const double s=(2.0*(col*column+column/2.0)/view_width-1)*half_fov;
  double dx=v.fx+v.rx*s,dz=v.fz+v.rz*s;
  const double length=std::hypot(dx,dz);dx/=length;dz/=length;
  const auto hit=FpsPlay::cast(v.x,v.z,dx,dz,60);
  const double ahead=(std::max)(0.05,hit.distance*(dx*v.fx+dz*v.fz));
  depth[static_cast<std::size_t>(col)]=ahead;
  if(!hit.hit)continue;
  const int top=int(v.horizon-v.focal*(wall_height-v.eye)/ahead);
  const int bottom=int(v.horizon+v.focal*v.eye/ahead);
  // Alternate cell tint so corners read, darker on x faces and with distance.
  const COLORREF base=((hit.c+hit.r)&1)?RGB(120,128,150):RGB(108,116,138);
  fill(dc,col*column,(std::max)(0,top),col*column+column,(std::min)(scene_height,bottom),
       shade(base,(hit.x_side?0.78:1.0)*(1.15-ahead/28)));
 }
 // Sprites, far to near.
 struct Thing { double x,z,radius,base,height; COLORREF colour; double distance; };
 std::vector<Thing> things;
 const auto add=[&](double x,double z,double r,double b,double h,COLORREF c){things.push_back({x,z,r,b,h,c,std::hypot(x-v.x,z-v.z)});};
 const auto way_out=game.exit();
 add(way_out.x,way_out.z,0.7,0,0.15,game.cores()>=FpsPlay::cores_needed?RGB(60,220,120):RGB(60,90,70));
 for(const auto& item:game.items()){
  if(item.taken)continue;
  switch(item.kind){
   case FpsPlay::ItemKind::Core:add(item.x,item.z,0.22,0.9,0.45,RGB(60,220,240));break;
   case FpsPlay::ItemKind::Medkit:add(item.x,item.z,0.3,0,0.4,RGB(220,70,70));break;
   case FpsPlay::ItemKind::Charge:add(item.x,item.z,0.28,0,0.35,RGB(230,200,70));break;
  }
 }
 for(const auto& d:game.drones()){
  const auto mode=d.brain.snapshot().mode;
  const COLORREF c=!d.active?RGB(70,70,76):mode==mtb::fps::NpcMode::Engage?RGB(235,70,60):
                   mode==mtb::fps::NpcMode::Investigate?RGB(235,170,60):RGB(170,90,220);
  add(d.x,d.z,FpsPlay::drone_radius,d.active?1.0:0.0,d.active?0.7:0.3,c);
 }
 std::sort(things.begin(),things.end(),[](const Thing& a,const Thing& b){return a.distance>b.distance;});
 for(const auto& t:things)sprite(dc,v,depth,t.x,t.z,t.radius,t.base,t.height,t.colour);
 // Crosshair.
 fill(dc,view_width/2-8,scene_height/2-1,view_width/2+8,scene_height/2+1,RGB(240,240,240));
 fill(dc,view_width/2-1,scene_height/2-8,view_width/2+1,scene_height/2+8,RGB(240,240,240));
 // Minimap, north up, top-right.
 const int cell_px=5,mx=view_width-FpsPlay::map_w*cell_px-8,my=8;
 for(int r=0;r<FpsPlay::map_h;++r)for(int c=0;c<FpsPlay::map_w;++c){
  const int top=my+(FpsPlay::map_h-1-r)*cell_px;
  fill(dc,mx+c*cell_px,top,mx+c*cell_px+cell_px,top+cell_px,FpsPlay::wall(c,r)?RGB(90,96,116):RGB(20,22,30));
 }
 const auto dot=[&](double x,double z,COLORREF colour){
  const int px=mx+int(x/FpsPlay::cell*cell_px),py=my+int((FpsPlay::map_h-z/FpsPlay::cell)*cell_px);
  fill(dc,px-2,py-2,px+2,py+2,colour);
 };
 for(const auto& item:game.items())if(!item.taken&&item.kind==FpsPlay::ItemKind::Core)dot(item.x,item.z,RGB(60,220,240));
 dot(way_out.x,way_out.z,RGB(60,220,120));
 for(const auto& d:game.drones())if(d.active)dot(d.x,d.z,RGB(235,70,60));
 dot(v.x,v.z,RGB(255,255,255));
 // HUD.
 SetBkMode(dc,TRANSPARENT);
 fill(dc,0,scene_height,view_width,view_height,RGB(11,16,32));
 const auto life=game.vitals();
 const auto& rules=game.vitals_rules();
 fill(dc,10,scene_height+8,160,scene_height+16,RGB(60,60,70));
 fill(dc,10,scene_height+8,10+int(150*life.health/rules.maximum_health),scene_height+16,life.health>40?RGB(60,190,90):RGB(210,70,60));
 fill(dc,10,scene_height+20,160,scene_height+26,RGB(40,44,60));
 fill(dc,10,scene_height+20,10+int(150*life.shield/rules.maximum_shield),scene_height+26,RGB(80,160,240));
 std::wstring status=L"Cores "+std::to_wstring(game.cores())+L"/"+std::to_wstring(FpsPlay::cores_needed);
 if(const auto t=game.tagger())status+=L"   Charge "+std::to_wstring(t->loaded)+L" / "+std::to_wstring(t->reserve)+(game.reloading()?L"  recharging":L"");
 status+=L"   Drones off "+std::to_wstring(game.tagged());
 text(dc,172,scene_height+4,status);
 text(dc,172,scene_height+22,L"WASD move  arrows or hold right mouse: look  Shift sprint  Space jump  Ctrl/click tag  R recharge  F5 restart  Esc close",RGB(150,166,190));
 const std::string said=game.message();
 if(!said.empty())text(dc,12,10,std::wstring(said.begin(),said.end()),RGB(240,220,160));
 if(life.eliminated)text(dc,240,180,L"Taken down. Respawning...",RGB(240,120,110));
 if(game.won())text(dc,220,180,L"Level complete.  Press F5 to play again",RGB(120,230,150));
}
inline void paint(HWND window){play_window::paint_scaled(window,view_width,view_height,draw);}
using play_window::key;

inline void tick(HWND window){
 const auto now=std::chrono::steady_clock::now();
 const double seconds=std::chrono::duration<double>(now-last_tick).count();
 last_tick=now;
 mtb::play_input::FpsFrame frame;
 mtb::input::GamepadState pad{};
 const bool front=GetForegroundWindow()==window;
 if(front){pad=gamepads.read(0);frame=mtb::play_input::fps(key,pad);}
 // Mouse look while the right button is held: read the movement, then put
 // the cursor back so it never runs off the screen.
 const bool looking=front&&key(VK_RBUTTON);
 if(looking){
  POINT at{};
  if(GetCursorPos(&at)){
   if(mouse_looking){
    frame.input.controller.mouse_right=double(at.x-mouse_anchor.x);
    frame.input.controller.mouse_up=double(mouse_anchor.y-at.y);
    SetCursorPos(mouse_anchor.x,mouse_anchor.y);
   }else{mouse_anchor=at;ShowCursor(FALSE);}
  }
 }else if(mouse_looking)ShowCursor(TRUE);
 mouse_looking=looking;
 const auto now_ms=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count());
 if(exit_gesture.update([&](int code){return front&&key(code);},pad,now_ms)){DestroyWindow(window);return;}
 if(restart.pressed(frame.restart))(void)game.reset();
 if(!game.update(seconds,frame.input))(void)game.reset();
 InvalidateRect(window,nullptr,FALSE);
}
inline LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM a,LPARAM b){
 switch(message){
  case WM_TIMER:tick(window);return 0;
  case WM_PAINT:paint(window);return 0;
  case WM_ERASEBKGND:return 1;
  case WM_DESTROY:
   KillTimer(window,1);
   if(mouse_looking){ShowCursor(TRUE);mouse_looking=false;}
   window_handle=nullptr;return 0;
 }
 return DefWindowProcW(window,message,a,b);
}
// Opens the level, or brings the open one forward.
inline bool open(HINSTANCE instance){
 if(window_handle){ShowWindow(window_handle,SW_RESTORE);SetForegroundWindow(window_handle);return true;}
 static bool registered=false;
 if(!registered){
  WNDCLASSW type{};
  type.lpfnWndProc=procedure;type.hInstance=instance;type.lpszClassName=L"MtbFpsPlay";
  type.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
  if(!RegisterClassW(&type))return false;
  registered=true;
 }
 if(!game.reset())return false;
 RECT size{0,0,view_width*3/2,view_height*3/2};
 AdjustWindowRect(&size,WS_OVERLAPPEDWINDOW,FALSE);
 window_handle=CreateWindowExW(0,L"MtbFpsPlay",L"MTBStudioX Pro - FPS Engine test level",WS_OVERLAPPEDWINDOW,
  CW_USEDEFAULT,CW_USEDEFAULT,size.right-size.left,size.bottom-size.top,nullptr,nullptr,instance,nullptr);
 if(!window_handle)return false;
 last_tick=std::chrono::steady_clock::now();
 exit_gesture.reset();
 restart=mtb::play_input::Edge{};
 if(!SetTimer(window_handle,1,15,nullptr)){DestroyWindow(window_handle);return false;}
 ShowWindow(window_handle,SW_SHOW);
 return true;
}
}
