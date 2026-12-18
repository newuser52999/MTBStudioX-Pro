#pragma once
// The native window's Video scenes panel (Clone Mode): a tool window listing
// the open project's video scenes, with fields to rename, trim and move the
// selected one, Duplicate, Delete, Undo and Redo, and Find scenes for an
// imported video (read on a worker thread; clone_scene_find_job.hpp). What
// each button does lives in clone_scene_panel.hpp and clone_scene_find_job.hpp
// (tested without a window); this file only copies text in and out of
// controls. The main window owns the workspace and panel,
// one per open project, and hands them over through `panel`.
#include <windows.h>
#include "clone_scene_panel.hpp"
#include "clone_scene_find_job.hpp"
#include <chrono>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace mtb::app::clone_mode_window {

// Set by the main window before open(): the open project's panel, or null
// when no project is open.
inline std::function<CloneScenePanel*()> panel;
// Called after every change, so the main window can mark the project unsaved.
inline std::function<void()> on_change;
// The open project's imported videos (asset id, name) for Find scenes.
inline std::function<std::vector<std::pair<std::uint64_t,std::wstring>>()> videos;
// The work that reads one video on the worker thread, or empty when its file
// cannot be found.
inline std::function<CloneSceneFindJob::Work(std::uint64_t)> find_work;
// Ask before Find scenes clears Undo (off during the window self-test).
inline bool ask_before_find=true;
inline CloneSceneFindJob find_job;
constexpr UINT_PTR find_timer=1;

inline HWND window_handle=nullptr;
inline std::wstring status;

enum Control : int { List=1,Name=2,From=3,To=4,Place=5,Video=6,Apply=10,Duplicate=11,Delete=12,Undo=13,Redo=14,Find=15,Status=20 };

inline std::wstring wide(const std::string& text){
 if(text.empty())return {};
 const int n=MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0);
 if(n<=0)return {};
 std::wstring out(static_cast<std::size_t>(n),L'\0');
 MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),out.data(),n);
 return out;
}
inline std::string utf8(const std::wstring& text){
 if(text.empty())return {};
 const int n=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
 if(n<=0)return {};
 std::string out(static_cast<std::size_t>(n),'\0');
 WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),out.data(),n,nullptr,nullptr);
 return out;
}
inline std::string field(int id){
 HWND control=GetDlgItem(window_handle,id);
 const int n=GetWindowTextLengthW(control);
 std::wstring text(static_cast<std::size_t>(n>0?n:0)+1U,L'\0');
 GetWindowTextW(control,text.data(),n+1);
 text.resize(static_cast<std::size_t>(n>0?n:0));
 return utf8(text);
}
inline void set_field(int id,const std::string& text){SetWindowTextW(GetDlgItem(window_handle,id),wide(text).c_str());}
inline void show_status(const std::wstring& text){status=text;if(window_handle)SetWindowTextW(GetDlgItem(window_handle,Status),text.c_str());}
inline void show_status(CloneSceneOutcome outcome){show_status(wide(clone_scene_message(outcome)));}

inline std::uint64_t selected_id(){
 HWND list=GetDlgItem(window_handle,List);
 const auto index=SendMessageW(list,LB_GETCURSEL,0,0);
 if(index==LB_ERR)return 0;
 return static_cast<std::uint64_t>(SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(index),0));
}
inline void fill_fields(std::uint64_t id){
 auto* p=panel?panel():nullptr;
 const auto f=p?p->fields(id):CloneSceneFields{};
 set_field(Name,f.name);set_field(From,f.from);set_field(To,f.to);set_field(Place,f.place);
}
inline std::uint64_t selected_video(){
 HWND box=GetDlgItem(window_handle,Video);
 const auto index=SendMessageW(box,CB_GETCURSEL,0,0);
 if(index==CB_ERR)return 0;
 return static_cast<std::uint64_t>(SendMessageW(box,CB_GETITEMDATA,static_cast<WPARAM>(index),0));
}
inline void fill_videos(){
 HWND box=GetDlgItem(window_handle,Video);
 const auto keep=selected_video();
 SendMessageW(box,CB_RESETCONTENT,0,0);
 auto* p=panel?panel():nullptr;
 if(p&&videos)for(const auto& [id,name]:videos()){
  const auto index=SendMessageW(box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
  if(index==CB_ERR||index==CB_ERRSPACE)continue;
  SendMessageW(box,CB_SETITEMDATA,static_cast<WPARAM>(index),static_cast<LPARAM>(id));
  if(id==keep)SendMessageW(box,CB_SETCURSEL,static_cast<WPARAM>(index),0);
 }
 if(SendMessageW(box,CB_GETCURSEL,0,0)==CB_ERR&&SendMessageW(box,CB_GETCOUNT,0,0)>0)
  SendMessageW(box,CB_SETCURSEL,0,0);
}
inline void update_buttons(){
 auto* p=panel?panel():nullptr;
 const bool busy=find_job.busy();
 SetWindowTextW(GetDlgItem(window_handle,Find),busy?L"Cancel":L"Find scenes");
 EnableWindow(GetDlgItem(window_handle,Find),busy||(p&&selected_video()!=0));
 EnableWindow(GetDlgItem(window_handle,Video),!busy);
 const bool scene=p&&selected_id()!=0;
 EnableWindow(GetDlgItem(window_handle,Apply),scene);
 EnableWindow(GetDlgItem(window_handle,Duplicate),scene);
 EnableWindow(GetDlgItem(window_handle,Delete),scene);
 EnableWindow(GetDlgItem(window_handle,Undo),p&&p->can_undo());
 EnableWindow(GetDlgItem(window_handle,Redo),p&&p->can_redo());
}

// The list changed (an edit here, another project, recovery): show it again
// with the workspace's selected scene picked.
inline void refresh(){
 if(!window_handle)return;
 HWND list=GetDlgItem(window_handle,List);
 SendMessageW(list,WM_SETREDRAW,FALSE,0);
 SendMessageW(list,LB_RESETCONTENT,0,0);
 auto* p=panel?panel():nullptr;
 const auto want=p?p->workspace().selected_scene_id():0;
 if(p)for(const auto& row:p->rows()){
  const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(row.text).c_str()));
  if(index==LB_ERR||index==LB_ERRSPACE)continue;
  SendMessageW(list,LB_SETITEMDATA,static_cast<WPARAM>(index),static_cast<LPARAM>(row.id));
  if(row.id==want)SendMessageW(list,LB_SETCURSEL,static_cast<WPARAM>(index),0);
 }
 SendMessageW(list,WM_SETREDRAW,TRUE,0);
 InvalidateRect(list,nullptr,TRUE);
 fill_fields(selected_id());
 if(!find_job.busy())fill_videos();
 SetWindowTextW(window_handle,p?L"Video scenes":L"Video scenes (no project open)");
 update_buttons();
}

inline void changed(){refresh();if(on_change)on_change();}

// Find scenes (or Cancel while a video is being read).
inline void find(){
 if(find_job.busy()){find_job.cancel();show_status(L"Cancelling...");return;}
 auto* p=panel?panel():nullptr;
 const auto asset=selected_video();
 if(!p||asset==0){show_status(L"Choose an imported video (Import MP4 on the Timeline band).");return;}
 auto work=find_work?find_work(asset):CloneSceneFindJob::Work{};
 if(!work){show_status(L"The video file is missing from the project folder.");return;}
 if(ask_before_find&&p->can_undo()&&
    MessageBoxW(window_handle,L"Find scenes replaces this video's scenes, and Undo cannot take that back. Continue?",
                L"Video scenes",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return;
 if(!find_job.start(p->workspace().editor().scenes(),asset,p->serial(),std::move(work))){
  show_status(L"Finding scenes could not start.");return;
 }
 SetTimer(window_handle,find_timer,100,nullptr);
 show_status(L"Looking for scene cuts... (Cancel stops)");
 update_buttons();
}
// Timer: commit the finished job on this (the UI) thread.
inline void poll_find(){
 auto done=find_job.poll();
 if(!done)return;
 KillTimer(window_handle,find_timer);
 auto* p=panel?panel():nullptr;
 const auto report=p?commit_found_scenes(*p,*done):CloneSceneFindReport{false,"No project is open. Nothing changed."};
 if(report.changed)changed();
 else update_buttons();
 show_status(wide(report.message));
}

inline void command(int id){
 auto* p=panel?panel():nullptr;
 if(!p){show_status(L"Open or create a project first.");return;}
 const auto now=std::chrono::steady_clock::now();
 const auto scene=selected_id();
 switch(id){
  case Apply:{
   const auto outcome=p->apply(scene,{field(Name),field(From),field(To),field(Place)},now);
   show_status(outcome);
   if(outcome==CloneSceneOutcome::Changed)changed();
   break;
  }
  case Duplicate:{
   const auto made=p->duplicate(scene,now);
   show_status(made?L"Scene copied after the original. Undo removes it.":L"Not copied: choose a scene, or the list is full.");
   if(made)changed();
   break;
  }
  case Delete:
   if(p->remove(scene,now)){show_status(L"Scene deleted. Undo brings it back.");changed();}
   else show_status(CloneSceneOutcome::NoScene);
   break;
  case Undo:{const auto o=p->undo(now);show_status(o==CloneSceneOutcome::Changed?L"Undone.":wide(clone_scene_message(o)));if(o==CloneSceneOutcome::Changed)changed();break;}
  case Redo:{const auto o=p->redo(now);show_status(o==CloneSceneOutcome::Changed?L"Redone.":wide(clone_scene_message(o)));if(o==CloneSceneOutcome::Changed)changed();break;}
  default:break;
 }
}

inline LRESULT procedure_impl(HWND window,UINT message,WPARAM a,LPARAM b){
 switch(message){
  case WM_CREATE:{
   const auto font=reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT));
   const auto make=[&](const wchar_t* type,const wchar_t* text,DWORD style,int x,int y,int w,int h,int id){
    HWND c=CreateWindowExW(type==std::wstring(L"EDIT")||type==std::wstring(L"LISTBOX")?WS_EX_CLIENTEDGE:0,type,text,WS_CHILD|WS_VISIBLE|style,
                           x,y,w,h,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
    if(c)SendMessageW(c,WM_SETFONT,font,TRUE);
   };
   make(L"STATIC",L"Video",0,10,14,40,20,0);
   make(L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,55,10,445,200,Video);
   make(L"BUTTON",L"Find scenes",WS_TABSTOP,510,9,120,26,Find);
   make(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,10,44,620,156,List);
   make(L"STATIC",L"Name",0,10,212,60,20,0);
   make(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,70,208,250,22,Name);
   make(L"STATIC",L"Timeline at",0,335,212,80,20,0);
   make(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,415,208,110,22,Place);
   make(L"STATIC",L"Video from",0,10,242,60,20,0);
   make(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,70,238,110,22,From);
   make(L"STATIC",L"to",0,190,242,20,20,0);
   make(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,210,238,110,22,To);
   make(L"STATIC",L"m:ss.mmm",0,335,242,80,20,0);
   make(L"BUTTON",L"Apply",WS_TABSTOP|BS_DEFPUSHBUTTON,10,272,90,26,Apply);
   make(L"BUTTON",L"Duplicate",WS_TABSTOP,110,272,90,26,Duplicate);
   make(L"BUTTON",L"Delete",WS_TABSTOP,210,272,90,26,Delete);
   make(L"BUTTON",L"Undo",WS_TABSTOP,330,272,90,26,Undo);
   make(L"BUTTON",L"Redo",WS_TABSTOP,430,272,90,26,Redo);
   make(L"STATIC",L"",SS_NOPREFIX,10,308,620,40,Status);
   return 0;
  }
  case WM_COMMAND:{
   const int id=LOWORD(a);
   if(id==List&&HIWORD(a)==LBN_SELCHANGE){
    auto* p=panel?panel():nullptr;
    const auto scene=selected_id();
    if(p)p->select(scene);
    fill_fields(scene);update_buttons();show_status(L"");
    return 0;
   }
   if(id==Video&&HIWORD(a)==CBN_SELCHANGE){update_buttons();return 0;}
   if(id==Find&&HIWORD(a)==BN_CLICKED){find();return 0;}
   if(id==IDOK){command(Apply);return 0;}  // Enter in a field
   if(HIWORD(a)==BN_CLICKED&&id>=Apply&&id<=Redo){command(id);return 0;}
   return 0;
  }
  case WM_TIMER:
   if(a==find_timer)poll_find();
   return 0;
  case WM_ACTIVATE:
   if(LOWORD(a)!=WA_INACTIVE)refresh();  // the project may have changed meanwhile
   return 0;
  case WM_CLOSE:DestroyWindow(window);return 0;
  case WM_DESTROY:
   // Closing drops a read in progress (the reader stops at its next frame).
   KillTimer(window,find_timer);
   find_job.cancel_and_wait();
   window_handle=nullptr;return 0;
 }
 return DefWindowProcW(window,message,a,b);
}
// No exception crosses back into Windows.
inline LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM a,LPARAM b) noexcept {
 try{return procedure_impl(window,message,a,b);}
 catch(...){show_status(L"That did not work: out of memory?");return 0;}
}

// Opens the panel beside `owner`, or brings the open one forward.
inline bool open(HINSTANCE instance,HWND owner){
 if(window_handle){ShowWindow(window_handle,SW_RESTORE);SetForegroundWindow(window_handle);refresh();return true;}
 static bool registered=false;
 if(!registered){
  WNDCLASSW type{};
  type.lpfnWndProc=procedure;
  type.hInstance=instance;
  type.lpszClassName=L"MtbCloneModeScenes";
  type.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
  type.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);
  if(!RegisterClassW(&type))return false;
  registered=true;
 }
 RECT size{0,0,640,356};
 AdjustWindowRectEx(&size,WS_OVERLAPPEDWINDOW,FALSE,WS_EX_TOOLWINDOW);
 window_handle=CreateWindowExW(WS_EX_TOOLWINDOW,L"MtbCloneModeScenes",L"Video scenes",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,
   CW_USEDEFAULT,CW_USEDEFAULT,size.right-size.left,size.bottom-size.top,owner,nullptr,instance,nullptr);
 if(!window_handle)return false;
 status.clear();
 refresh();
 ShowWindow(window_handle,SW_SHOW);
 return true;
}
inline void close(){if(window_handle)DestroyWindow(window_handle);}
} // namespace mtb::app::clone_mode_window
