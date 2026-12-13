#pragma once
// The character builder: the model's own window, laid out from the model's
// lists so a new measure or option appears here without touching this file.
#include <windows.h>
#include "../Core/character_model.hpp"
#include "atomic_file.hpp"
#include "theme.hpp"
#include <filesystem>
#include <fstream>
#include <string>

namespace mtb::app::character_window {
using mtb::character::CharacterModel;
inline constexpr int row_height=26,slider_width=190,value_width=56,label_width=130;
inline constexpr int column_one=16,column_two=430,column_three=820,window_width=1180,window_height=760;
// Control ids, each block as long as the model's own list.
inline constexpr int id_body=1000;                                  // one per measure
inline constexpr int id_face=id_body+int(mtb::character::body_count);
inline constexpr int id_part=id_face+int(mtb::character::face_count);
inline constexpr int id_option=id_part+int(mtb::character::part_count);
inline constexpr int id_lod=id_option+int(mtb::character::option_count);
inline constexpr int id_type=id_lod+int(mtb::character::lod_count);
inline constexpr int id_name=id_type+int(mtb::character::BodyType::Count);
inline constexpr int id_save=id_name+1,id_load=id_name+2,id_reset=id_name+3,id_summary=id_name+4;

inline CharacterModel* model=nullptr;              // owned by the application
inline std::filesystem::path* project_folder=nullptr;
inline HWND window_handle=nullptr;

inline std::wstring measure_text(double value,bool metres){
 wchar_t text[32]{};
 swprintf(text,32,metres?L"%.2f m":L"%.2f",value);
 return text;
}
inline void refresh_values(HWND w){
 if(!model)return;
 using namespace mtb::character;
 for(unsigned i=0;i<body_count;++i){
  const auto which=static_cast<Body>(i);
  const auto range=body_range(which);
  const auto value=model->body(which);
  const int position=int(std::lround((value-range.low)/(range.high-range.low)*100));
  SetScrollPos(GetDlgItem(w,id_body+int(i)),SB_CTL,position,TRUE);
  SetDlgItemTextW(w,id_body+int(i)+500,measure_text(value,which==Body::Height).c_str());
 }
 for(unsigned i=0;i<face_count;++i){
  SetScrollPos(GetDlgItem(w,id_face+int(i)),SB_CTL,int(std::lround(model->face(static_cast<Face>(i))*100)),TRUE);
  SetDlgItemTextW(w,id_face+int(i)+500,measure_text(model->face(static_cast<Face>(i)),false).c_str());
 }
 for(unsigned i=0;i<part_count;++i)
  CheckDlgButton(w,id_part+int(i),model->part_shown(static_cast<Part>(i))?BST_CHECKED:BST_UNCHECKED);
 for(unsigned i=0;i<option_count;++i)
  CheckDlgButton(w,id_option+int(i),model->option(static_cast<Option>(i))?BST_CHECKED:BST_UNCHECKED);
 for(unsigned i=0;i<lod_count;++i)
  CheckDlgButton(w,id_lod+int(i),model->lod_enabled(i)?BST_CHECKED:BST_UNCHECKED);
 std::wstring summary=L"Body type: "+std::wstring(body_type_name(model->body_type()))+
  L"      Triangles shown: "+std::to_wstring(model->triangles(0));
 unsigned hidden=0;
 for(unsigned i=0;i<part_count;++i)if(!model->part_shown(static_cast<Part>(i)))++hidden;
 if(hidden)summary+=L"      Parts hidden: "+std::to_wstring(hidden);
 SetDlgItemTextW(w,id_summary,summary.c_str());
}
inline std::filesystem::path character_file(){
 if(!project_folder||project_folder->empty())return {};
 return *project_folder/L"Character.mtbChar";
}
inline void save_character(HWND w){
 const auto path=character_file();
 if(path.empty()){MessageBoxW(w,L"Save the project first so the character has somewhere to live.",L"Character",MB_OK|MB_ICONINFORMATION);return;}
 const bool saved=mtb::app::save_atomically(path,[&](const std::filesystem::path& temporary){
  std::ofstream out(temporary);
  const bool written=model&&model->save(out);out.close();
  return written&&bool(out);
 },[](const std::filesystem::path& temporary,const std::filesystem::path& target){
  return MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
 });
 MessageBoxW(w,saved?L"Character saved beside the project.":L"The character could not be saved.",
             L"Character",MB_OK|(saved?MB_ICONINFORMATION:MB_ICONWARNING));
}
inline void load_character(HWND w){
 const auto path=character_file();
 std::ifstream in(path);
 if(path.empty()||!in){MessageBoxW(w,L"No saved character was found beside this project.",L"Character",MB_OK|MB_ICONINFORMATION);return;}
 if(!model||!CharacterModel::load(in,*model)){
  MessageBoxW(w,L"That character file could not be read; the character you have is unchanged.",L"Character",MB_OK|MB_ICONWARNING);return;
 }
 SetDlgItemTextW(w,id_name,model->name().c_str());
 refresh_values(w);
}
inline void create_rows(HWND w,int x,int y,const wchar_t* heading,int first_id,unsigned count,
                        const wchar_t* (*name)(unsigned)){
 CreateWindowW(L"STATIC",heading,WS_CHILD|WS_VISIBLE,x,y,label_width+slider_width,22,w,nullptr,nullptr,nullptr);
 for(unsigned i=0;i<count;++i){
  const int row=y+26+int(i)*row_height;
  CreateWindowW(L"STATIC",name(i),WS_CHILD|WS_VISIBLE,x,row+3,label_width,20,w,nullptr,nullptr,nullptr);
  CreateWindowW(L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_HORZ,x+label_width,row,slider_width,20,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(first_id+int(i))),nullptr,nullptr);
  SetScrollRange(GetDlgItem(w,first_id+int(i)),SB_CTL,0,100,FALSE);
  CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,x+label_width+slider_width+8,row+3,value_width,20,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(first_id+int(i)+500)),nullptr,nullptr);
 }
}
inline LRESULT CALLBACK procedure(HWND w,UINT m,WPARAM a,LPARAM b){
 using namespace mtb::character;
 if(m==WM_CREATE){
  create_rows(w,column_one,16,L"Body size and shape",id_body,body_count,
              [](unsigned i){return body_name(static_cast<Body>(i));});
  create_rows(w,column_two,16,L"Face",id_face,face_count,
              [](unsigned i){return face_name(static_cast<Face>(i));});
  int y=16;
  CreateWindowW(L"STATIC",L"Body type",WS_CHILD|WS_VISIBLE,column_three,y,200,22,w,nullptr,nullptr,nullptr);
  for(unsigned i=0;i<static_cast<unsigned>(BodyType::Count);++i)
   CreateWindowW(L"BUTTON",body_type_name(static_cast<BodyType>(i)),WS_CHILD|WS_VISIBLE,
                 column_three+int(i%3)*110,y+26+int(i/3)*30,104,26,w,
                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_type+int(i))),nullptr,nullptr);
  y+=96;
  CreateWindowW(L"STATIC",L"Parts shown",WS_CHILD|WS_VISIBLE,column_three,y,200,22,w,nullptr,nullptr,nullptr);
  for(unsigned i=0;i<part_count;++i)
   CreateWindowW(L"BUTTON",part_name(static_cast<Part>(i)),WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,
                 column_three+int(i%2)*170,y+26+int(i/2)*24,166,22,w,
                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_part+int(i))),nullptr,nullptr);
  y+=26+int((part_count+1)/2)*24+12;
  CreateWindowW(L"STATIC",L"Simulation",WS_CHILD|WS_VISIBLE,column_three,y,200,22,w,nullptr,nullptr,nullptr);
  const wchar_t* options[]={L"Real-time cloth",L"Hair physics",L"Body collision",L"Self collision",L"Wind effect"};
  for(unsigned i=0;i<option_count;++i)
   CreateWindowW(L"BUTTON",options[i],WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,
                 column_three+int(i%2)*170,y+26+int(i/2)*24,166,22,w,
                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_option+int(i))),nullptr,nullptr);
  y+=26+int((option_count+1)/2)*24+12;
  CreateWindowW(L"STATIC",L"Levels of detail",WS_CHILD|WS_VISIBLE,column_three,y,200,22,w,nullptr,nullptr,nullptr);
  for(unsigned i=0;i<lod_count;++i){
   std::wstring label=L"LOD"+std::to_wstring(i)+L"  "+std::to_wstring(mtb::character::lod_budget[i]/1000)+L"K";
   CreateWindowW(L"BUTTON",label.c_str(),WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,
                 column_three+int(i)*84,y+26,80,22,w,
                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_lod+int(i))),nullptr,nullptr);
  }
  const int bottom=window_height-96;
  CreateWindowW(L"STATIC",L"Character name",WS_CHILD|WS_VISIBLE,column_one,bottom+4,110,20,w,nullptr,nullptr,nullptr);
  CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,column_one+114,bottom,240,24,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_name)),nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Save character",WS_CHILD|WS_VISIBLE,column_one+370,bottom,150,26,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_save)),nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Load character",WS_CHILD|WS_VISIBLE,column_one+530,bottom,150,26,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_load)),nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Start over",WS_CHILD|WS_VISIBLE,column_one+690,bottom,130,26,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_reset)),nullptr,nullptr);
  CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,column_one,bottom+36,window_width-40,22,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_summary)),nullptr,nullptr);
  if(model)SetDlgItemTextW(w,id_name,model->name().c_str());
  refresh_values(w);
  return 0;
 }
 if(m==WM_HSCROLL&&b&&model){
  const int id=GetDlgCtrlID(reinterpret_cast<HWND>(b));
  const bool is_body=id>=id_body&&id<id_face;
  const bool is_face=id>=id_face&&id<id_part;
  if(!is_body&&!is_face)return 0;
  const auto bar=reinterpret_cast<HWND>(b);
  int position=GetScrollPos(bar,SB_CTL);
  switch(LOWORD(a)){
   case SB_LINELEFT:--position;break;
   case SB_LINERIGHT:++position;break;
   case SB_PAGELEFT:position-=10;break;
   case SB_PAGERIGHT:position+=10;break;
   case SB_THUMBTRACK: case SB_THUMBPOSITION:position=HIWORD(a);break;
   case SB_LEFT:position=0;break;
   case SB_RIGHT:position=100;break;
   default:return 0;
  }
  position=position<0?0:(position>100?100:position);
  if(is_body){
   const auto which=static_cast<Body>(id-id_body);
   const auto range=body_range(which);
   model->set_body(which,range.low+(range.high-range.low)*position/100.0);
  }else model->set_face(static_cast<Face>(id-id_face),position/100.0);
  refresh_values(w);
  return 0;
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&model){
  const int id=LOWORD(a);
  if(id>=id_type&&id<id_name){model->apply_body_type(static_cast<BodyType>(id-id_type));refresh_values(w);return 0;}
  if(id>=id_part&&id<id_option){
   const auto part=static_cast<Part>(id-id_part);
   model->show_part(part,IsDlgButtonChecked(w,id)==BST_CHECKED);
   refresh_values(w);return 0;
  }
  if(id>=id_option&&id<id_lod){
   model->set_option(static_cast<Option>(id-id_option),IsDlgButtonChecked(w,id)==BST_CHECKED);
   refresh_values(w);return 0;
  }
  if(id>=id_lod&&id<id_type){
   const unsigned level=static_cast<unsigned>(id-id_lod);
   if(!model->enable_lod(level,IsDlgButtonChecked(w,id)==BST_CHECKED))
    CheckDlgButton(w,id,BST_CHECKED); // the full-detail model is always kept
   refresh_values(w);return 0;
  }
  if(id==id_save){
   wchar_t name[160]{};
   if(GetDlgItemTextW(w,id_name,name,160)>0&&!model->set_name(name))
    MessageBoxW(w,L"That name cannot be used; the previous one was kept.",L"Character",MB_OK|MB_ICONINFORMATION);
   save_character(w);return 0;
  }
  if(id==id_load){load_character(w);return 0;}
  if(id==id_reset){
   model->reset();
   SetDlgItemTextW(w,id_name,model->name().c_str());
   refresh_values(w);return 0;
  }
 }
 if(m==WM_ERASEBKGND){
  RECT rc{};GetClientRect(w,&rc);
  if(HBRUSH back=CreateSolidBrush(RGB(theme::window.r,theme::window.g,theme::window.b))){
   FillRect(reinterpret_cast<HDC>(a),&rc,back);DeleteObject(back);
  }
  return 1;
 }
 if(m==WM_CTLCOLORSTATIC||m==WM_CTLCOLORBTN){
  static HBRUSH back=CreateSolidBrush(RGB(theme::window.r,theme::window.g,theme::window.b));
  SetBkColor(reinterpret_cast<HDC>(a),RGB(theme::window.r,theme::window.g,theme::window.b));
  SetTextColor(reinterpret_cast<HDC>(a),RGB(theme::text.r,theme::text.g,theme::text.b));
  return reinterpret_cast<LRESULT>(back);
 }
 if(m==WM_CTLCOLOREDIT){
  static HBRUSH field=CreateSolidBrush(RGB(theme::field.r,theme::field.g,theme::field.b));
  SetBkColor(reinterpret_cast<HDC>(a),RGB(theme::field.r,theme::field.g,theme::field.b));
  SetTextColor(reinterpret_cast<HDC>(a),RGB(theme::text.r,theme::text.g,theme::text.b));
  return reinterpret_cast<LRESULT>(field);
 }
 if(m==WM_DESTROY){window_handle=nullptr;return 0;}
 return DefWindowProcW(w,m,a,b);
}
// Opens the builder, or brings the open one forward.
inline bool open(HINSTANCE instance,CharacterModel& character,std::filesystem::path& folder){
 model=&character;project_folder=&folder;
 if(window_handle){ShowWindow(window_handle,SW_RESTORE);SetForegroundWindow(window_handle);return true;}
 static bool registered=false;
 if(!registered){
  WNDCLASSW type{};
  type.lpfnWndProc=procedure;type.hInstance=instance;type.lpszClassName=L"MtbCharacterBuilder";
  type.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
  if(!RegisterClassW(&type))return false;
  registered=true;
 }
 RECT size{0,0,window_width,window_height};
 AdjustWindowRect(&size,WS_OVERLAPPEDWINDOW,FALSE);
 window_handle=CreateWindowExW(0,L"MtbCharacterBuilder",L"MTBStudioX Pro - Character builder",WS_OVERLAPPEDWINDOW,
  CW_USEDEFAULT,CW_USEDEFAULT,size.right-size.left,size.bottom-size.top,nullptr,nullptr,instance,nullptr);
 if(!window_handle)return false;
 ShowWindow(window_handle,SW_SHOW);
 return true;
}
}
