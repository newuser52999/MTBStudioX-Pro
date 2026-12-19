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
inline constexpr int id_morph=id_name+1;                            // one per shape that moves
inline constexpr int id_rig=id_morph+int(mtb::character::morph_count);
inline constexpr int id_library=id_rig+int(mtb::character::rig_count);
inline constexpr int id_save=id_library+1,id_load=id_library+2,id_reset=id_library+3;
inline constexpr int id_summary=id_library+4,id_open=id_library+5;
// What the character wears: a slot, the piece's name and its material.
inline constexpr int id_slot=id_open+1,id_piece=id_open+2,id_material=id_open+3;
inline constexpr int id_wear=id_open+4,id_take_off=id_open+5,id_hair=id_open+6; // three colour fields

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
 for(unsigned i=0;i<morph_count;++i){
  SetScrollPos(GetDlgItem(w,id_morph+int(i)),SB_CTL,int(std::lround(model->morph(static_cast<Morph>(i))*100)),TRUE);
  SetDlgItemTextW(w,id_morph+int(i)+500,measure_text(model->morph(static_cast<Morph>(i)),false).c_str());
 }
 for(unsigned i=0;i<rig_count;++i)
  CheckDlgButton(w,id_rig+int(i),model->rig_step(static_cast<RigStep>(i))?BST_CHECKED:BST_UNCHECKED);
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
 unsigned dressed=0;
 for(unsigned i=0;i<slot_count;++i)if(!model->worn(static_cast<Slot>(i)).piece.empty())++dressed;
 summary+=L"      Pieces worn: "+std::to_wstring(dressed);
 SetDlgItemTextW(w,id_summary,summary.c_str());
}
inline const wchar_t* morph_name(unsigned i){
 const wchar_t* names[]={L"Smile",L"Frown",L"Blink left",L"Blink right",L"Brow up",L"Brow down",L"Mouth open"};
 return i<mtb::character::morph_count?names[i]:L"";
}
inline const wchar_t* rig_name(unsigned i){
 const wchar_t* names[]={L"Create rig",L"Auto rig",L"Retarget",L"IK feet and hands",
                         L"Physics (cloth, hair)",L"Colliders",L"Weight paint"};
 return i<mtb::character::rig_count?names[i]:L"";
}
// Characters live together in the project, one file each.
inline std::filesystem::path library_folder(){
 if(!project_folder||project_folder->empty())return {};
 return *project_folder/L"Characters";
}
inline void show_slot(HWND w){
 if(!model)return;
 const auto chosen=SendDlgItemMessageW(w,id_slot,CB_GETCURSEL,0,0);
 if(chosen<0||chosen>=static_cast<LRESULT>(mtb::character::slot_count))return;
 const auto& worn=model->worn(static_cast<mtb::character::Slot>(chosen));
 SetDlgItemTextW(w,id_piece,worn.piece.c_str());
 SendDlgItemMessageW(w,id_material,CB_SETCURSEL,static_cast<WPARAM>(worn.material),0);
 const auto colour=model->hair_colour();
 SetDlgItemInt(w,id_hair,colour.r,FALSE);SetDlgItemInt(w,id_hair+1,colour.g,FALSE);SetDlgItemInt(w,id_hair+2,colour.b,FALSE);
}
inline std::filesystem::path character_file(){
 const auto folder=library_folder();
 if(folder.empty()||!model)return {};
 return folder/(model->name()+L".mtbChar");
}
// Lists the characters saved with this project.
inline void refresh_library(HWND w){
 const auto list=GetDlgItem(w,id_library);
 if(!list)return;
 SendMessageW(list,LB_RESETCONTENT,0,0);
 const auto folder=library_folder();
 std::error_code ec;
 if(folder.empty()||!std::filesystem::is_directory(folder,ec)||ec)return;
 for(const auto& entry:std::filesystem::directory_iterator(folder,ec)){
  if(ec)break;
  if(!entry.is_regular_file(ec)||ec)continue;
  if(entry.path().extension()!=L".mtbChar")continue;
  SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(entry.path().stem().c_str()));
 }
}
inline void save_character(HWND w){
 const auto path=character_file();
 if(path.empty()){MessageBoxW(w,L"Save the project first so the character has somewhere to live.",L"Character",MB_OK|MB_ICONINFORMATION);return;}
 std::error_code ec;
 std::filesystem::create_directories(path.parent_path(),ec);
 const bool saved=mtb::app::save_atomically(path,[&](const std::filesystem::path& temporary){
  std::ofstream out(temporary);
  const bool written=model&&model->save(out);out.close();
  return written&&bool(out);
 },[](const std::filesystem::path& temporary,const std::filesystem::path& target){
  return MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
 });
 if(saved)refresh_library(w);
 MessageBoxW(w,saved?L"Character saved with the project.":L"The character could not be saved.",
             L"Character",MB_OK|(saved?MB_ICONINFORMATION:MB_ICONWARNING));
}
// Opens the character chosen in the library, or the one that is open by name.
inline void load_character(HWND w,bool from_library){
 auto path=character_file();
 if(from_library){
  const auto list=GetDlgItem(w,id_library);
  const auto index=list?SendMessageW(list,LB_GETCURSEL,0,0):LB_ERR;
  if(index==LB_ERR){MessageBoxW(w,L"Choose a character in the library first.",L"Character",MB_OK|MB_ICONINFORMATION);return;}
  wchar_t chosen[160]{};
  if(SendMessageW(list,LB_GETTEXT,static_cast<WPARAM>(index),reinterpret_cast<LPARAM>(chosen))==LB_ERR)return;
  const auto folder=library_folder();
  if(folder.empty())return;
  path=folder/(std::wstring(chosen)+L".mtbChar");
 }
 std::ifstream in(path);
 if(path.empty()||!in){MessageBoxW(w,L"That character could not be opened.",L"Character",MB_OK|MB_ICONINFORMATION);return;}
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
  create_rows(w,column_two,370,L"Shapes that move",id_morph,morph_count,morph_name);
  CreateWindowW(L"STATIC",L"Character library",WS_CHILD|WS_VISIBLE,column_one,392,300,22,w,nullptr,nullptr,nullptr);
  CreateWindowW(L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,
                column_one,418,370,150,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_library)),nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Open the one chosen",WS_CHILD|WS_VISIBLE,column_one,574,180,26,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_load)),nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Open by name",WS_CHILD|WS_VISIBLE,column_one+190,574,180,26,w,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_open)),nullptr,nullptr);
  {
   const auto slots=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,column_one,606,120,220,w,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_slot)),nullptr,nullptr);
   for(unsigned i=0;i<slot_count;++i)SendMessageW(slots,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(slot_name(static_cast<Slot>(i))));
   SendMessageW(slots,CB_SETCURSEL,0,0);
   CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,column_one+126,606,150,24,w,
                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_piece)),nullptr,nullptr);
   const auto materials=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,column_one+282,606,100,220,w,
                                      reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_material)),nullptr,nullptr);
   for(unsigned i=0;i<material_count;++i)SendMessageW(materials,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(material_name(static_cast<Material>(i))));
   CreateWindowW(L"BUTTON",L"Wear",WS_CHILD|WS_VISIBLE,column_one,636,90,24,w,
                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_wear)),nullptr,nullptr);
   CreateWindowW(L"BUTTON",L"Take off",WS_CHILD|WS_VISIBLE,column_one+96,636,90,24,w,
                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_take_off)),nullptr,nullptr);
   CreateWindowW(L"STATIC",L"Hair RGB",WS_CHILD|WS_VISIBLE,column_one+194,640,64,20,w,nullptr,nullptr,nullptr);
   for(int c=0;c<3;++c)
    CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,column_one+262+c*40,636,36,24,w,
                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_hair+c)),nullptr,nullptr);
  }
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
  const int rig_top=y+60; // under the levels of detail
  CreateWindowW(L"STATIC",L"Rig",WS_CHILD|WS_VISIBLE,column_three,rig_top,200,22,w,nullptr,nullptr,nullptr);
  for(unsigned i=0;i<rig_count;++i)
   CreateWindowW(L"BUTTON",rig_name(i),WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,
                 column_three+int(i%2)*170,rig_top+26+int(i/2)*24,166,22,w,
                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id_rig+int(i))),nullptr,nullptr);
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
  refresh_library(w);
  show_slot(w);
  refresh_values(w);
  return 0;
 }
 if(m==WM_HSCROLL&&b&&model){
  const int id=GetDlgCtrlID(reinterpret_cast<HWND>(b));
  const bool is_body=id>=id_body&&id<id_face;
  const bool is_face=id>=id_face&&id<id_part;
  const bool is_morph=id>=id_morph&&id<id_rig;
  if(!is_body&&!is_face&&!is_morph)return 0;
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
  }else if(is_face)model->set_face(static_cast<Face>(id-id_face),position/100.0);
  else model->set_morph(static_cast<Morph>(id-id_morph),position/100.0);
  refresh_values(w);
  return 0;
 }
 if(m==WM_COMMAND&&model&&LOWORD(a)==id_slot&&HIWORD(a)==CBN_SELCHANGE){show_slot(w);return 0;}
 if(m==WM_COMMAND&&model&&LOWORD(a)>=id_hair&&LOWORD(a)<id_hair+3&&HIWORD(a)==EN_KILLFOCUS){
  BOOL r_ok=FALSE,g_ok=FALSE,b_ok=FALSE;
  const auto r=GetDlgItemInt(w,id_hair,&r_ok,FALSE),g=GetDlgItemInt(w,id_hair+1,&g_ok,FALSE),b=GetDlgItemInt(w,id_hair+2,&b_ok,FALSE);
  if(r_ok&&g_ok&&b_ok&&r<256&&g<256&&b<256)
   model->set_hair_colour({static_cast<std::uint8_t>(r),static_cast<std::uint8_t>(g),static_cast<std::uint8_t>(b)});
  show_slot(w);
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
  if(id>=id_rig&&id<id_library){
   model->set_rig_step(static_cast<RigStep>(id-id_rig),IsDlgButtonChecked(w,id)==BST_CHECKED);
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
  if(id==id_load){load_character(w,true);show_slot(w);return 0;}
  if(id==id_open){load_character(w,false);show_slot(w);return 0;}
  if(id==id_wear||id==id_take_off){
   const auto chosen=SendDlgItemMessageW(w,id_slot,CB_GETCURSEL,0,0);
   const auto material=SendDlgItemMessageW(w,id_material,CB_GETCURSEL,0,0);
   if(chosen<0||chosen>=static_cast<LRESULT>(slot_count))return 0;
   const auto slot=static_cast<Slot>(chosen);
   if(id==id_take_off)model->take_off(slot);
   else{
    wchar_t piece[160]{};
    GetDlgItemTextW(w,id_piece,piece,160);
    if(!model->wear(slot,piece,material<0||material>=static_cast<LRESULT>(material_count)?Material::Cloth:static_cast<Material>(material)))
     MessageBoxW(w,L"That piece cannot be worn: use a name of up to 120 characters on one line.",L"Character",MB_OK|MB_ICONINFORMATION);
   }
   show_slot(w);refresh_values(w);return 0;
  }
  if(id==id_reset){
   model->reset();
   show_slot(w);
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
