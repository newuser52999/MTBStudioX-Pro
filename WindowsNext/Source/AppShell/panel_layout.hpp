#pragma once
#include <array>
#include <cstdint>
#include <istream>
#include <ostream>
#include <string>
#include <vector>
// The panel arrangement behind the window: which panels are shown, where each
// one sits, which are floating on which screen, and how a saved arrangement is
// restored. Screen coordinates are virtual-desktop coordinates, so a panel can
// be remembered on a second monitor and brought back when that monitor is gone.
namespace mtb::app {
enum class PanelId : unsigned {
 ScenePreview,TextEditor,CodeEditor,AiPrompt,CharacterGenerator,StageGenerator,
 VoiceGenerator,VideoEditor,AudioEditor,AssetBrowser,Timeline,Physics,
 Rendering,Performance,BuildExport,Diagnostics,Count
};
inline constexpr unsigned panel_count=static_cast<unsigned>(PanelId::Count);
inline const wchar_t* panel_title(PanelId id){
 switch(id){
  case PanelId::ScenePreview:return L"Scene preview";
  case PanelId::TextEditor:return L"Text and dialogue";
  case PanelId::CodeEditor:return L"Code editor";
  case PanelId::AiPrompt:return L"AI prompt workspace";
  case PanelId::CharacterGenerator:return L"Character generator";
  case PanelId::StageGenerator:return L"Stage generator";
  case PanelId::VoiceGenerator:return L"Voice generator";
  case PanelId::VideoEditor:return L"Video editor";
  case PanelId::AudioEditor:return L"Audio editor";
  case PanelId::AssetBrowser:return L"Asset browser";
  case PanelId::Timeline:return L"Timeline";
  case PanelId::Physics:return L"MTBX physics";
  case PanelId::Rendering:return L"MTB LSR Pro";
  case PanelId::Performance:return L"Performance monitor";
  case PanelId::BuildExport:return L"Build and export";
  case PanelId::Diagnostics:return L"Diagnostics";
  case PanelId::Count:break;
 }
 return L"";
}
enum class Dock : unsigned { Left,Centre,Right,Bottom,Floating,Count };
struct PanelRect {
 int x=0,y=0,width=0,height=0;
 int right()const{return x+width;}
 int bottom()const{return y+height;}
 bool valid()const{return width>=min_size&&height>=min_size&&
  x>-1'000'000&&y>-1'000'000&&right()<1'000'000&&bottom()<1'000'000;}
 bool overlaps(const PanelRect& other)const{
  return x<other.right()&&other.x<right()&&y<other.bottom()&&other.y<bottom();
 }
 static constexpr int min_size=160;
};
// A screen's usable area, as the system reports it.
struct Screen { PanelRect work; bool primary=false; };
struct PanelState {
 bool visible=true;
 Dock dock=Dock::Centre;
 unsigned order=0;          // position within that dock, lowest first
 PanelRect floating{0,0,640,420}; // used while the panel is floating
};
class PanelLayout {
 std::array<PanelState,panel_count> panels_{};
 PanelId fullscreen_=PanelId::Count;
 static bool known(PanelId id){return static_cast<unsigned>(id)<panel_count;}
 void apply_standard(){
  fullscreen_=PanelId::Count;
  const struct {PanelId id;Dock dock;unsigned order;} places[]={
   {PanelId::ScenePreview,Dock::Centre,0},{PanelId::TextEditor,Dock::Centre,1},
   {PanelId::CodeEditor,Dock::Centre,2},{PanelId::AiPrompt,Dock::Right,0},
   {PanelId::CharacterGenerator,Dock::Left,0},{PanelId::StageGenerator,Dock::Left,1},
   {PanelId::VoiceGenerator,Dock::Left,2},{PanelId::VideoEditor,Dock::Bottom,0},
   {PanelId::AudioEditor,Dock::Bottom,1},{PanelId::AssetBrowser,Dock::Bottom,2},
   {PanelId::Timeline,Dock::Bottom,3},{PanelId::Physics,Dock::Right,1},
   {PanelId::Rendering,Dock::Right,2},{PanelId::Performance,Dock::Right,3},
   {PanelId::BuildExport,Dock::Right,4},{PanelId::Diagnostics,Dock::Bottom,4},
  };
  for(const auto& place:places)
   panels_[static_cast<unsigned>(place.id)]=
    {true,place.dock,place.order,{80+int(place.order)*40,80+int(place.order)*40,640,420}};
 }
public:
 PanelLayout(){apply_standard();}
 // The arrangement a new window opens with.
 static PanelLayout standard(){return PanelLayout{};}
 const PanelState& panel(PanelId id)const{return panels_[static_cast<unsigned>(id)];}
 bool visible(PanelId id)const{return known(id)&&panels_[static_cast<unsigned>(id)].visible;}
 unsigned visible_count()const{
  unsigned count=0;
  for(const auto& panel:panels_)if(panel.visible)++count;
  return count;
 }
 bool set_visible(PanelId id,bool visible){
  if(!known(id))return false;
  panels_[static_cast<unsigned>(id)].visible=visible;
  if(!visible&&fullscreen_==id)fullscreen_=PanelId::Count;
  return true;
 }
 void show_all(){for(auto& panel:panels_)panel.visible=true;}
 // Hiding everything leaves the window empty, which is allowed: the panel
 // manager can bring any panel back.
 void hide_all(){for(auto& panel:panels_)panel.visible=false;fullscreen_=PanelId::Count;}
 bool dock(PanelId id,Dock where,unsigned order){
  if(!known(id)||static_cast<unsigned>(where)>=static_cast<unsigned>(Dock::Count)||order>=panel_count)return false;
  auto& panel=panels_[static_cast<unsigned>(id)];
  panel.dock=where;panel.order=order;
  return true;
 }
 // Takes a panel out of the window, at the given place on the desktop.
 bool detach(PanelId id,const PanelRect& at){
  if(!known(id)||!at.valid())return false;
  auto& panel=panels_[static_cast<unsigned>(id)];
  panel.dock=Dock::Floating;panel.floating=at;panel.visible=true;
  return true;
 }
 // One panel at a time fills the window; showing it also makes it visible.
 bool set_fullscreen(PanelId id){
  if(!known(id))return false;
  panels_[static_cast<unsigned>(id)].visible=true;
  fullscreen_=id;
  return true;
 }
 void clear_fullscreen(){fullscreen_=PanelId::Count;}
 bool fullscreen(PanelId& id)const{
  if(!known(fullscreen_))return false;
  id=fullscreen_;return true;
 }
 // Brings floating panels back onto the screens that exist now, so an
 // arrangement saved with a second monitor still opens without one. A panel
 // keeps its place while enough of it is on a screen. Returns how many moved.
 unsigned fit_to_screens(const std::vector<Screen>& screens){
  if(screens.empty())return 0;
  const auto& home=[&]()->const Screen&{
   for(const auto& screen:screens)if(screen.primary)return screen;
   return screens.front();
  }();
  unsigned moved=0;
  for(auto& panel:panels_){
   if(panel.dock!=Dock::Floating)continue;
   bool seen=false;
   for(const auto& screen:screens){
    if(!screen.work.valid())continue;
    const PanelRect visible_part{
     (std::max)(panel.floating.x,screen.work.x),(std::max)(panel.floating.y,screen.work.y),
     (std::min)(panel.floating.right(),screen.work.right())-(std::max)(panel.floating.x,screen.work.x),
     (std::min)(panel.floating.bottom(),screen.work.bottom())-(std::max)(panel.floating.y,screen.work.y)};
    if(visible_part.width>=PanelRect::min_size/2&&visible_part.height>=PanelRect::min_size/2){seen=true;break;}
   }
   if(seen)continue;
   const auto& work=home.work;
   PanelRect next=panel.floating;
   next.width=(std::min)(next.width,(std::max)(PanelRect::min_size,work.width));
   next.height=(std::min)(next.height,(std::max)(PanelRect::min_size,work.height));
   next.x=work.x+(std::max)(0,(work.width-next.width)/2);
   next.y=work.y+(std::max)(0,(work.height-next.height)/2);
   panel.floating=next;
   ++moved;
  }
  return moved;
 }
 static constexpr const char* format="MTB_PANELS_1";
 bool save(std::ostream& out)const{
  out<<format<<' '<<panel_count<<' '<<static_cast<unsigned>(fullscreen_)<<'\n';
  for(const auto& panel:panels_)
   out<<int(panel.visible)<<' '<<static_cast<unsigned>(panel.dock)<<' '<<panel.order<<' '
      <<panel.floating.x<<' '<<panel.floating.y<<' '<<panel.floating.width<<' '<<panel.floating.height<<'\n';
  return bool(out);
 }
 // Anything unreadable leaves the given layout untouched, so a damaged file
 // opens the standard arrangement rather than an empty window.
 static bool load(std::istream& in,PanelLayout& result){
  std::string magic;unsigned count=0,fullscreen=0;
  if(!(in>>magic>>count>>fullscreen)||magic!=format||count!=panel_count||fullscreen>panel_count)return false;
  PanelLayout next;
  for(auto& panel:next.panels_){
   int visible=0;unsigned dock=0,order=0;PanelRect rect;
   if(!(in>>visible>>dock>>order>>rect.x>>rect.y>>rect.width>>rect.height))return false;
   if((visible!=0&&visible!=1)||dock>=static_cast<unsigned>(Dock::Count)||order>=panel_count||!rect.valid())return false;
   panel={visible!=0,static_cast<Dock>(dock),order,rect};
  }
  next.fullscreen_=static_cast<PanelId>(fullscreen);
  if(known(next.fullscreen_)&&!next.panels_[fullscreen].visible)return false;
  result=next;return true;
 }
};
}
