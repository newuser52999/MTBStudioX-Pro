#pragma once
// The native stage editor's own view: the project's stage drawn with GDI in a
// tool window, where objects, start points, a lift's end and a door's key are
// dragged as in the Qt editor's Stage Studio. What a press picks up and what a
// drop does live in stage_view_drag.hpp (tested without a window); this file
// only paints and passes the mouse on. The main window owns the stage, undo
// and the object list, and hears about every drop through on_drop.
#include <windows.h>
#include "stage_view_drag.hpp"
#include "../Core/stage_play.hpp"
#include <cwchar>
#include <functional>
#include <string>

namespace mtb::app::stage_view_window {
using mtb::stage::ObjectKind;

// Set by the main window before open().
// stage: the open project's stage, or false when no project is open.
inline std::function<bool(stage::InteractiveStage*&,stage::StageCheckpointSystem*&)> stage;
// A drop changed the stage (before is the stage as it was) or was refused.
inline std::function<void(const stage_view::Drop&,stage_edit::StageSnapshot&& before)> on_drop;
// A press selected an object (id > 0), a start point (id < 0) or nothing (0).
inline std::function<void(long long item)> on_select;

inline HWND window_handle=nullptr;
inline stage_view::Drag drag;
inline std::wstring status;   // the last refusal, shown at the bottom

inline constexpr double pw=stage::StagePlay::player_width,ph=stage::StagePlay::player_height;

inline bool current(stage::InteractiveStage*& objects,stage::StageCheckpointSystem*& points){
 objects=nullptr;points=nullptr;
 return stage&&stage(objects,points)&&objects&&points;
}
inline stage_view::View view_for(HWND window,const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points){
 RECT rc{};GetClientRect(window,&rc);
 return stage_view::fit(stage_view::world_bounds(objects,points.snapshot(),pw,ph),rc.right,rc.bottom-22);
}

// The main window changed the stage (an edit, undo, another project): repaint.
inline void refresh(){
 if(!window_handle)return;
 drag.cancel();
 if(GetCapture()==window_handle)ReleaseCapture();
 InvalidateRect(window_handle,nullptr,FALSE);
}
// The object list selected this item: show it selected here too.
inline void select(long long item){
 drag.selected_object=item>0?static_cast<std::uint64_t>(item):0;
 drag.selected_point=item<0?static_cast<std::uint64_t>(-item):0;
 if(window_handle)InvalidateRect(window_handle,nullptr,FALSE);
}

namespace paint_detail {
inline RECT r(const stage_view::Rect& x){
 return {LONG(std::lround(x.x)),LONG(std::lround(x.y)),LONG(std::lround(x.right())),LONG(std::lround(x.bottom()))};
}
inline void box(HDC dc,const stage_view::Rect& x,COLORREF fill,COLORREF edge,int width=1,int style=PS_SOLID,bool filled=true){
 const auto rect=r(x);
 HPEN pen=CreatePen(style,width,edge);
 const auto old_pen=SelectObject(dc,pen);
 SetDCBrushColor(dc,fill);
 const auto old_brush=SelectObject(dc,filled?GetStockObject(DC_BRUSH):GetStockObject(NULL_BRUSH));
 Rectangle(dc,rect.left,rect.top,(std::max)(rect.right,rect.left+1),(std::max)(rect.bottom,rect.top+1));
 SelectObject(dc,old_brush);SelectObject(dc,old_pen);DeleteObject(pen);
}
inline void dot(HDC dc,const stage_view::Rect& x,COLORREF fill){
 const auto rect=r(x);
 SetDCBrushColor(dc,fill);
 const auto old_brush=SelectObject(dc,GetStockObject(DC_BRUSH));
 const auto old_pen=SelectObject(dc,GetStockObject(BLACK_PEN));
 Ellipse(dc,rect.left,rect.top,rect.right,rect.bottom);
 SelectObject(dc,old_pen);SelectObject(dc,old_brush);
}
inline void line(HDC dc,double x1,double y1,double x2,double y2,COLORREF color,int style=PS_DOT){
 HPEN pen=CreatePen(style,1,color);const auto old=SelectObject(dc,pen);
 MoveToEx(dc,int(std::lround(x1)),int(std::lround(y1)),nullptr);LineTo(dc,int(std::lround(x2)),int(std::lround(y2)));
 SelectObject(dc,old);DeleteObject(pen);
}
inline void flag(HDC dc,const stage_view::View& v,double x,double y,COLORREF color,bool strong){
 const auto rect=v.to_screen(stage_view::player_rect(x,y,pw,ph));
 box(dc,rect,color,strong?RGB(255,255,255):color,strong?2:1,PS_SOLID,false);
 line(dc,rect.x,rect.y,rect.x,rect.y-18,color,PS_SOLID);
 const POINT tip[3]{{LONG(std::lround(rect.x)),LONG(std::lround(rect.y-18))},
                    {LONG(std::lround(rect.x+14)),LONG(std::lround(rect.y-13))},
                    {LONG(std::lround(rect.x)),LONG(std::lround(rect.y-8))}};
 SetDCBrushColor(dc,color);
 const auto old_brush=SelectObject(dc,GetStockObject(DC_BRUSH));
 const auto old_pen=SelectObject(dc,GetStockObject(NULL_PEN));
 Polygon(dc,tip,3);
 SelectObject(dc,old_pen);SelectObject(dc,old_brush);
}
inline COLORREF kind_color(ObjectKind kind,bool enabled){
 static const COLORREF colors[]={RGB(96,140,80),RGB(230,200,60),RGB(170,110,70),RGB(90,160,210),RGB(150,120,200),RGB(220,70,60)};
 const auto c=colors[(std::min)(static_cast<unsigned>(kind),5u)];
 if(enabled)return c;
 return RGB(GetRValue(c)/3+30,GetGValue(c)/3+30,GetBValue(c)/3+40);
}
inline void text(HDC dc,int x,int y,const std::wstring& value){
 TextOutW(dc,x,y,value.c_str(),static_cast<int>(value.size()));
}
}

inline void draw(HDC dc,const RECT& rc){
 using namespace paint_detail;
 SetDCBrushColor(dc,RGB(28,38,56));FillRect(dc,&rc,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(220,225,235));
 stage::InteractiveStage* objects=nullptr;stage::StageCheckpointSystem* points=nullptr;
 if(!current(objects,points)){text(dc,10,10,L"Create or open a project to edit its stage here.");return;}
 if(objects->objects().empty()&&points->size()==0){
  text(dc,10,10,L"No stage yet. Generate one or add objects in the main window.");return;
 }
 const auto v=view_for(window_handle,*objects,*points);
 const bool held_object=drag.dragging()&&(drag.held().part==stage_view::Part::Body||drag.held().part==stage_view::Part::Corner);
 for(const auto& o:objects->objects()){
  auto colour=kind_color(o.kind,o.enabled);
  if(held_object&&o.visual.id==drag.held().id)colour=RGB(GetRValue(colour)/2,GetGValue(colour)/2,GetBValue(colour)/2);
  const bool chosen=o.visual.id==drag.selected_object;
  const auto rect=v.to_screen(o.visual.bounds);
  box(dc,rect,colour,chosen?RGB(255,255,255):RGB(GetRValue(colour)*5/8,GetGValue(colour)*5/8,GetBValue(colour)*5/8),chosen?2:1);
  if(chosen&&!drag.dragging())box(dc,stage_view::corner_handle(rect),RGB(255,255,255),RGB(0,0,0));
 }
 // The selected lift's far end and the selected door's key.
 if(const auto* o=objects->find(drag.selected_object)){
  if(stage_edit::is_lift(*o)){
   const bool moving=drag.dragging()&&drag.held().part==stage_view::Part::LiftEnd;
   const auto end=moving?drag.target():[&]{const auto e=stage_edit::lift_end_box(*o);return stage_view::Rect{e.x,e.y,e.width,e.height};}();
   const auto colour=moving?(drag.fits(*objects,*points)?RGB(120,230,150):RGB(240,90,80)):RGB(90,160,210);
   const auto shown=v.to_screen(end);
   const auto from=v.to_screen(o->visual.bounds);
   line(dc,from.x+from.width/2,from.y+from.height/2,shown.x+shown.width/2,shown.y+shown.height/2,colour);
   box(dc,shown,colour,colour,1,PS_DASH,false);
   const auto grip=moving?stage_view::Rect{shown.x+shown.width/2-6,shown.y+shown.height/2-6,12,12}:stage_view::end_grip(*o,v);
   dot(dc,grip,colour);
  }
  if(o->kind==ObjectKind::Door){
   const bool moving=drag.dragging()&&drag.held().part==stage_view::Part::DoorKey;
   auto grip=stage_view::key_grip(*o,v);
   COLORREF colour=RGB(240,200,70);
   if(moving){
    grip={v.screen_x(drag.key_x())-6,v.screen_y(drag.key_y())-6,12,12};
    colour=drag.fits(*objects,*points)?RGB(120,230,150):RGB(240,90,80);
   }
   if(const auto* key=o->locked&&!moving?objects->find(o->required_key):nullptr){
    const auto k=v.to_screen(key->visual.bounds);
    line(dc,grip.x+6,grip.y+6,k.x+k.width/2,k.y+k.height/2,colour);
   }
   dot(dc,grip,colour);
  }
 }
 if(held_object){
  const auto colour=drag.fits(*objects,*points)?RGB(120,230,150):RGB(240,90,80);
  box(dc,v.to_screen(drag.target()),colour,colour,2,PS_DASH,false);
 }
 // Start points: play begins at the green one.
 for(const auto& s:points->snapshot()){
  auto colour=s.active?RGB(120,230,150):RGB(190,200,230);
  if(drag.dragging()&&drag.held().part==stage_view::Part::StartPoint&&s.id==drag.held().id)colour=RGB(90,100,120);
  flag(dc,v,s.x,s.y,colour,s.id==drag.selected_point&&!drag.dragging());
 }
 if(drag.dragging()&&drag.held().part==stage_view::Part::StartPoint){
  stage_edit::StartPlace place;
  if(stage_edit::stand_start_point(*objects,drag.middle_x(),drag.middle_y(),place,pw,ph))flag(dc,v,place.x,place.y,RGB(120,230,150),true);
  else flag(dc,v,drag.middle_x()-pw/2,drag.middle_y()-ph/2,RGB(240,90,80),false);
 }
 text(dc,8,rc.bottom-20,status.empty()
  ?std::to_wstring(objects->objects().size())+L" objects, "+std::to_wstring(points->size())+
   L" start points. Drag to move; the corner resizes; Esc cancels a drag."
  :status);
}

inline void paint(HWND window){
 PAINTSTRUCT ps{};HDC dc=BeginPaint(window,&ps);
 RECT rc{};GetClientRect(window,&rc);
 // Drawn off screen first, so dragging does not flicker.
 HDC back=CreateCompatibleDC(dc);
 HBITMAP bits=back?CreateCompatibleBitmap(dc,(std::max)(1L,rc.right),(std::max)(1L,rc.bottom)):nullptr;
 if(back&&bits){
  const auto old=SelectObject(back,bits);
  SelectObject(back,GetStockObject(DEFAULT_GUI_FONT));
  draw(back,rc);
  BitBlt(dc,0,0,rc.right,rc.bottom,back,0,0,SRCCOPY);
  SelectObject(back,old);
 }else draw(dc,rc);
 if(bits)DeleteObject(bits);
 if(back)DeleteDC(back);
 EndPaint(window,&ps);
}

inline double mouse_x(LPARAM b){return static_cast<short>(LOWORD(b));}
inline double mouse_y(LPARAM b){return static_cast<short>(HIWORD(b));}

inline LRESULT CALLBACK procedure_impl(HWND window,UINT message,WPARAM a,LPARAM b){
 switch(message){
  case WM_PAINT:paint(window);return 0;
  case WM_ERASEBKGND:return 1;
  case WM_SIZE:InvalidateRect(window,nullptr,FALSE);return 0;
  case WM_LBUTTONDOWN:{
   stage::InteractiveStage* objects=nullptr;stage::StageCheckpointSystem* points=nullptr;
   if(!current(objects,points))return 0;
   SetFocus(window);
   const auto before_object=drag.selected_object,before_point=drag.selected_point;
   drag.press(*objects,*points,view_for(window,*objects,*points),mouse_x(b),mouse_y(b),pw,ph);
   if(drag.active())SetCapture(window);
   status.clear();
   if(on_select&&(drag.selected_object!=before_object||drag.selected_point!=before_point))
    on_select(drag.selected_object?static_cast<long long>(drag.selected_object):-static_cast<long long>(drag.selected_point));
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  case WM_MOUSEMOVE:{
   if(!drag.active())return 0;
   stage::InteractiveStage* objects=nullptr;stage::StageCheckpointSystem* points=nullptr;
   if(!current(objects,points)){drag.cancel();return 0;}
   if(drag.move(view_for(window,*objects,*points),mouse_x(b),mouse_y(b)))InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  case WM_LBUTTONUP:{
   if(!drag.active())return 0;
   stage::InteractiveStage* objects=nullptr;stage::StageCheckpointSystem* points=nullptr;
   if(!current(objects,points)){drag.cancel();ReleaseCapture();return 0;}
   // The view's own move may not have arrived for the last pixels.
   drag.move(view_for(window,*objects,*points),mouse_x(b),mouse_y(b));
   stage_edit::StageSnapshot before{*objects,*points};
   const auto drop=drag.release(*objects,*points);
   ReleaseCapture();
   if(drop.outcome==stage_view::Outcome::Refused)status=std::wstring(L"Not changed: ")+stage_view::drop_text(drop)+L".";
   if(drop.outcome!=stage_view::Outcome::Nothing&&on_drop)on_drop(drop,std::move(before));
   InvalidateRect(window,nullptr,FALSE);
   return 0;
  }
  case WM_KEYDOWN:
   if(a==VK_ESCAPE&&drag.active()){drag.cancel();ReleaseCapture();InvalidateRect(window,nullptr,FALSE);}
   return 0;
  case WM_CAPTURECHANGED:
   if(reinterpret_cast<HWND>(b)!=window&&drag.active()){drag.cancel();InvalidateRect(window,nullptr,FALSE);}
   return 0;
  case WM_DESTROY:drag.cancel();window_handle=nullptr;return 0;
 }
 return DefWindowProcW(window,message,a,b);
}
// No exception crosses back into Windows: a failure only cancels the drag.
inline LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM a,LPARAM b) noexcept {
 try{return procedure_impl(window,message,a,b);}
 catch(...){drag.cancel();if(GetCapture()==window)ReleaseCapture();return 0;}
}

// Opens the view beside `owner`, or brings the open one forward.
inline bool open(HINSTANCE instance,HWND owner){
 if(window_handle){ShowWindow(window_handle,SW_RESTORE);SetForegroundWindow(window_handle);InvalidateRect(window_handle,nullptr,FALSE);return true;}
 static bool registered=false;
 if(!registered){
  WNDCLASSW type{};
  type.lpfnWndProc=procedure;
  type.hInstance=instance;
  type.lpszClassName=L"MtbStageView";
  type.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
  if(!RegisterClassW(&type))return false;
  registered=true;
 }
 RECT size{0,0,960,480};
 AdjustWindowRectEx(&size,WS_OVERLAPPEDWINDOW,FALSE,WS_EX_TOOLWINDOW);
 window_handle=CreateWindowExW(WS_EX_TOOLWINDOW,L"MtbStageView",L"Stage view",WS_OVERLAPPEDWINDOW,
   CW_USEDEFAULT,CW_USEDEFAULT,size.right-size.left,size.bottom-size.top,owner,nullptr,instance,nullptr);
 if(!window_handle)return false;
 status.clear();drag.cancel();
 ShowWindow(window_handle,SW_SHOW);
 return true;
}
inline void close(){if(window_handle)DestroyWindow(window_handle);}
} // namespace mtb::app::stage_view_window
