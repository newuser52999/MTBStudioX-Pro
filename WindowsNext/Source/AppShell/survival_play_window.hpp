#pragma once
// The Survival Horror test level (survival::SurvivalPlay), seen from above and
// drawn with GDI in its own window.
#include <windows.h>
#include "../Core/survival_play.hpp"
#include "../Core/windows_gamepad.hpp"
#include <chrono>
#include <cmath>
#include <cwchar>
#include <string>

namespace mtb::app::survival_play_window {
using mtb::survival::SurvivalPlay;
inline constexpr int scale=40;                                  // pixels per metre
inline constexpr int view_width=int(SurvivalPlay::world_w*scale),view_height=int(SurvivalPlay::world_h*scale)+40;
inline SurvivalPlay game;
inline mtb::input::XInputDevices gamepads;
inline std::chrono::steady_clock::time_point last_tick;
inline bool restart_held=false;
inline HWND window_handle=nullptr;

// World metres to view pixels; north is up.
inline RECT to_view(const mtb::scene2d::Bounds& b){
 const int top=view_height-40-int(std::lround((b.y+b.height)*scale));
 return {LONG(std::lround(b.x*scale)),LONG(top),LONG(std::lround((b.x+b.width)*scale)),LONG(top+std::lround(b.height*scale))};
}
inline void fill(HDC dc,const mtb::scene2d::Bounds& b,COLORREF colour){
 const auto r=to_view(b);
 SetDCBrushColor(dc,colour);
 FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
inline void text(HDC dc,int x,int y,const std::wstring& value,COLORREF colour=RGB(226,235,247)){
 SetTextColor(dc,colour);
 TextOutW(dc,x,y,value.c_str(),static_cast<int>(value.size()));
}
inline void draw(HDC dc){
 RECT all{0,0,view_width,view_height};
 SetDCBrushColor(dc,RGB(14,14,20));
 FillRect(dc,&all,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 // The house: floor, walls, the cellar door and the way out.
 fill(dc,{0.5,0.5,SurvivalPlay::world_w-1,SurvivalPlay::world_h-1},RGB(34,32,40));
 // Light falls off around the player, so the far rooms stay dark.
 const auto& p=game.player();
 for(int ring=4;ring>=1;--ring){
  const double radius=ring*1.6;
  const int shade=26+(5-ring)*7;
  HBRUSH glow=CreateSolidBrush(RGB(shade+8,shade+4,shade));
  HPEN none=static_cast<HPEN>(GetStockObject(NULL_PEN));
  if(glow){
   const auto old_brush=SelectObject(dc,glow);const auto old_pen=SelectObject(dc,none);
   const auto c=to_view({p.x+SurvivalPlay::size/2-radius,p.y+SurvivalPlay::size/2-radius,radius*2,radius*2});
   Ellipse(dc,c.left,c.top,c.right,c.bottom);
   SelectObject(dc,old_pen);SelectObject(dc,old_brush);DeleteObject(glow);
  }
 }
 for(const auto& wall:game.walls())fill(dc,wall,RGB(70,66,80));
 fill(dc,game.exit(),RGB(40,120,70));
 if(!game.door_open())fill(dc,game.door(),RGB(120,78,40));
 for(const auto& item:game.items()){
  if(item.taken)continue;
  fill(dc,item.bounds,item.id==SurvivalPlay::key_id?RGB(220,190,60):RGB(200,60,60));
 }
 // The stalker, and the player with a line for where they face.
 const auto& s=game.stalker();
 fill(dc,{s.x,s.y,SurvivalPlay::size,SurvivalPlay::size},RGB(150,24,30));
 fill(dc,{p.x,p.y,SurvivalPlay::size,SurvivalPlay::size},RGB(220,226,240));
 const double rad=p.heading*0.017453292519943295;
 const auto centre=to_view({p.x+SurvivalPlay::size/2,p.y+SurvivalPlay::size/2,0,0});
 HPEN facing=CreatePen(PS_SOLID,3,RGB(34,211,238));
 if(facing){
  const auto old=SelectObject(dc,facing);
  MoveToEx(dc,centre.left,centre.top,nullptr);
  LineTo(dc,centre.left+int(std::sin(rad)*18),centre.top-int(std::cos(rad)*18));
  SelectObject(dc,old);DeleteObject(facing);
 }
 // Health, inventory and help along the bottom.
 SetBkMode(dc,TRANSPARENT);
 const int hud=view_height-38;
 SetDCBrushColor(dc,RGB(11,16,32));RECT bar{0,hud-2,view_width,view_height};FillRect(dc,&bar,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 SetDCBrushColor(dc,RGB(60,60,70));RECT back{10,hud+4,164,hud+16};FillRect(dc,&back,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 const int life=int(game.health()*1.5);
 SetDCBrushColor(dc,game.health()>40?RGB(60,190,90):RGB(210,70,60));RECT left{12,hud+6,12+life,hud+14};FillRect(dc,&left,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 std::wstring held=L"Inventory: ";
 if(game.inventory().has_key(SurvivalPlay::key_id))held+=L"cellar key  ";
 if(const auto kits=game.inventory().count(SurvivalPlay::medkit_id))held+=L"medkit x"+std::to_wstring(kits)+L"  ";
 if(held==L"Inventory: ")held+=L"empty";
 text(dc,176,hud+2,held);
 text(dc,520,hud+2,game.style()==mtb::survival::ControlStyle::ClassicTank?L"Controls: tank (Tab)":L"Controls: modern (Tab)");
 text(dc,10,hud+20,L"W/S or up/down: move   A/D: turn   Shift: walk   E: use   R: restart",RGB(150,166,190));
 const std::string said=game.message();
 if(!said.empty())text(dc,250,12,std::wstring(said.begin(),said.end()),RGB(240,220,160));
 if(game.won())text(dc,300,200,L"You escaped.  Press R to play again",RGB(120,230,150));
}
inline void paint(HWND window){
 PAINTSTRUCT ps{};
 HDC target=BeginPaint(window,&ps);
 RECT client{};GetClientRect(window,&client);
 HDC buffer=CreateCompatibleDC(target);
 HBITMAP bitmap=buffer?CreateCompatibleBitmap(target,view_width,view_height):nullptr;
 if(bitmap){
  const auto previous=SelectObject(buffer,bitmap);
  draw(buffer);
  const double fit=(std::min)(double(client.right)/view_width,double(client.bottom)/view_height);
  const int w=int(view_width*fit),h=int(view_height*fit),x=(client.right-w)/2,y=(client.bottom-h)/2;
  HBRUSH black=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
  RECT bars[4]={{0,0,client.right,y},{0,y+h,client.right,client.bottom},{0,y,x,y+h},{x+w,y,client.right,y+h}};
  for(const auto& b:bars)FillRect(target,&b,black);
  SetStretchBltMode(target,COLORONCOLOR);
  StretchBlt(target,x,y,w,h,buffer,0,0,view_width,view_height,SRCCOPY);
  SelectObject(buffer,previous);DeleteObject(bitmap);
 }
 if(buffer)DeleteDC(buffer);
 EndPaint(window,&ps);
}
inline bool key(int code){return (GetAsyncKeyState(code)&0x8000)!=0;}
inline void tick(HWND window){
 const auto now=std::chrono::steady_clock::now();
 const double seconds=std::chrono::duration<double>(now-last_tick).count();
 last_tick=now;
 mtb::survival::SurvivalInput input;
 bool restart=false;
 if(GetForegroundWindow()==window){
  input.move_y=(key('W')||key(VK_UP)?1.0:0.0)-(key('S')||key(VK_DOWN)?1.0:0.0);
  input.move_x=(key('D')||key(VK_RIGHT)?1.0:0.0)-(key('A')||key(VK_LEFT)?1.0:0.0);
  input.walk=key(VK_SHIFT);
  input.use=key('E');
  input.swap_controls=key(VK_TAB);
  restart=key('R');
  const auto pad=gamepads.read(0);
  if(pad.connected){
   if(std::abs(pad.lx)>.2)input.move_x=pad.lx;
   if(std::abs(pad.ly)>.2)input.move_y=pad.ly;
   input.use=input.use||(pad.buttons&0x1000)!=0;            // A
   input.walk=input.walk||(pad.buttons&0x2000)!=0;          // B
   input.swap_controls=input.swap_controls||(pad.buttons&0x8000)!=0; // Y
   restart=restart||(pad.buttons&0x0010)!=0;                // Start
  }
 }
 if(restart&&!restart_held)game.reset();
 restart_held=restart;
 if(!game.update(seconds,input))game.reset();
 InvalidateRect(window,nullptr,FALSE);
}
inline LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM a,LPARAM b){
 switch(message){
  case WM_TIMER:tick(window);return 0;
  case WM_PAINT:paint(window);return 0;
  case WM_ERASEBKGND:return 1;
  case WM_DESTROY:KillTimer(window,1);window_handle=nullptr;return 0;
 }
 return DefWindowProcW(window,message,a,b);
}
// Opens the level, or brings the open one forward.
inline bool open(HINSTANCE instance){
 if(window_handle){ShowWindow(window_handle,SW_RESTORE);SetForegroundWindow(window_handle);return true;}
 static bool registered=false;
 if(!registered){
  WNDCLASSW type{};
  type.lpfnWndProc=procedure;type.hInstance=instance;type.lpszClassName=L"MtbSurvivalPlay";
  type.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
  if(!RegisterClassW(&type))return false;
  registered=true;
 }
 if(!game.reset())return false;
 RECT size{0,0,view_width,view_height};
 AdjustWindowRect(&size,WS_OVERLAPPEDWINDOW,FALSE);
 window_handle=CreateWindowExW(0,L"MtbSurvivalPlay",L"MTBStudioX Pro - Survival Horror test level",WS_OVERLAPPEDWINDOW,
  CW_USEDEFAULT,CW_USEDEFAULT,size.right-size.left,size.bottom-size.top,nullptr,nullptr,instance,nullptr);
 if(!window_handle)return false;
 last_tick=std::chrono::steady_clock::now();
 if(!SetTimer(window_handle,1,15,nullptr)){DestroyWindow(window_handle);return false;}
 ShowWindow(window_handle,SW_SHOW);
 return true;
}
}
