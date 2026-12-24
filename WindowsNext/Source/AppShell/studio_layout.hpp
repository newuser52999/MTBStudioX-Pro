#pragma once
// The studio layout from the owner's GUI concepts (gui-preview branch,
// docs/gui-preview): a workspace list on the left, one page at a time in the
// middle, an inspector on the right. Pages are the Dashboard (studio tiles)
// and each panel band of the classic single scrolling window; every control
// keeps its place inside its band, so the panels themselves are unchanged.
// Free of <windows.h> so it can be tested anywhere.
#include "panel_sections.hpp"
#include <algorithm>
#include <vector>

namespace mtb::app::studio {

inline constexpr int nav_width=230;          // workspace list
inline constexpr int content_width=640;      // the classic panels are 620 wide
inline constexpr int inspector_width=300;
inline constexpr int header_height=180;      // clear the Connectivity row at y=140
inline constexpr int nav_item_height=34,nav_top=56;
inline constexpr int tile_width=300,tile_height=86,tile_gap=12,tiles_top=header_height+44;
inline constexpr int default_window_width=nav_width+content_width+inspector_width+16;   // + frame
inline constexpr int default_window_height=900;

struct Rect { int x=0,y=0,width=0,height=0; };
struct Frame { Rect nav,content,inspector; };

// The three columns for a client area. A window too narrow for all three drops
// the inspector first; the middle never gets narrower than its panels.
inline Frame frame(int client_width,int client_height){
 Frame f;
 const int h=(std::max)(0,client_height);
 f.nav={0,0,nav_width,h};
 const bool room=client_width>=nav_width+content_width+inspector_width;
 const int inspector=room?inspector_width:0;
 const int content=(std::max)(content_width,client_width-nav_width-inspector);
 f.content={nav_width,0,content,h};
 f.inspector={nav_width+content,0,inspector,h};
 return f;
}

// A page: the Dashboard, or one panel band.
struct Page {
 bool dashboard=true;
 PanelId panel=PanelId::Count;
 bool operator==(const Page& o)const{return dashboard==o.dashboard&&(dashboard||panel==o.panel);}
};
inline std::vector<Page> pages(const std::vector<PanelSection>& sections){
 std::vector<Page> out{{true,PanelId::Count}};
 for(const auto& s:sections)out.push_back({false,s.id});
 return out;
}
inline const wchar_t* page_title(const Page& p){return p.dashboard?L"Dashboard":panel_title(p.panel);}
inline constexpr bool uses_dialogue(PanelId id){
 return id==PanelId::TextEditor||id==PanelId::VoiceGenerator;
}

// One line under each studio tile: what the page holds today.
inline const wchar_t* tile_note(PanelId id){
 switch(id){
  case PanelId::Performance:return L"Engine, project, frame timing";
  case PanelId::AudioEditor:return L"Audio devices and mixing";
  case PanelId::CharacterGenerator:return L"Characters, sprites, animation";
  case PanelId::ScenePreview:return L"DX12 preview, fighting preview";
  case PanelId::VideoEditor:return L"Images and video preview";
  case PanelId::Physics:return L"Physics, controllers, fighters";
  case PanelId::VoiceGenerator:return L"Select a voice, speak and replay lines";
  case PanelId::StageGenerator:return L"Stage editor, play test";
  case PanelId::AssetBrowser:return L"Shared project assets";
  case PanelId::Timeline:return L"Movie timeline, MP4, WAV";
  case PanelId::Diagnostics:return L"Stage objects, checks";
  case PanelId::TextEditor:return L"Dialogue lines, free Windows voices";
  default:return L"";
 }
}

// Where a classic control goes on a page. `section` is the band the control
// belongs to (nullptr for the settings above the first band).
struct Placement { bool visible=false; int x=0,y=0; };
inline Placement place(int x,int y,const PanelSection* section,const Page& page,const Frame& f,int scroll_y){
 Placement p;
 if(!section){p.visible=true;p.x=f.content.x+x;p.y=y-scroll_y;return p;}        // settings header
 if(page.dashboard)return p;
 // The same selected line and voice are available from both pages. Put
 // the requested controls first and keep the other group directly below.
 int offset=0;
 if(section->id!=page.panel){
  if(page.panel==PanelId::VoiceGenerator&&section->id==PanelId::TextEditor)offset=voice_section.height();
  else if(page.panel==PanelId::TextEditor&&section->id==PanelId::VoiceGenerator)offset=dialogue_section.height();
  else return p;
 }
 p.visible=true;p.x=f.content.x+x;p.y=header_height+offset+(y-section->top)-scroll_y;
 return p;
}
// The band a control belongs to, from its classic height.
inline const PanelSection* section_of(const std::vector<PanelSection>& sections,int y){
 for(const auto& s:sections)if(y>=s.top&&y<s.bottom)return &s;
 return nullptr;
}

// Dashboard tiles: one per panel page, two columns under the header.
inline Rect tile(const Frame& f,std::size_t index,int scroll_y){
 const int columns=(std::max)(1,(f.content.width-tile_gap)/(tile_width+tile_gap));
 const int col=static_cast<int>(index%static_cast<std::size_t>(columns)),row=static_cast<int>(index/static_cast<std::size_t>(columns));
 return {f.content.x+20+col*(tile_width+tile_gap),tiles_top+row*(tile_height+tile_gap)-scroll_y,tile_width,tile_height};
}
// How far the middle column scrolls for a page.
inline int content_height(const Page& page,const std::vector<PanelSection>& sections,const Frame& f){
 if(page.dashboard){
  if(sections.empty())return tiles_top;
  const auto last=tile(f,sections.size()-1,0);
  return last.y+last.height+20;
 }
 if(uses_dialogue(page.panel))
  return header_height+dialogue_section.height()+voice_section.height()+20;
 for(const auto& s:sections)if(s.id==page.panel)return header_height+s.height()+20;
 return header_height;
}
// The workspace list entry for page `index`.
inline Rect nav_item(std::size_t index){
 return {12,nav_top+static_cast<int>(index)*(nav_item_height+6),nav_width-24,nav_item_height};
}

} // namespace mtb::app::studio
