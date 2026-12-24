#pragma once
#include "panel_layout.hpp"
#include <array>
#include <vector>
// Until each panel has a window of its own, the panels are bands of the one
// scrolling window. Hiding a panel takes its band out and closes the gap, so
// the window holds only what the panel manager is showing.
namespace mtb::app {
struct PanelSection {
 PanelId id=PanelId::Count;
 int top=0,bottom=0;         // the band this panel occupies in the full window
 constexpr int height()const{return bottom-top;}
};
inline constexpr PanelSection dialogue_section{PanelId::TextEditor,3220,3420};
inline constexpr PanelSection voice_section{PanelId::VoiceGenerator,3420,3490};
// Where each panel's controls live in the window. Bands do not overlap and are
// listed from the top down. Panels with no controls yet are left out.
inline std::vector<PanelSection> window_sections(){
 return {
  {PanelId::Performance,160,270},
  {PanelId::AudioEditor,270,335},
  {PanelId::CharacterGenerator,335,465},
  {PanelId::ScenePreview,465,815},
  {PanelId::VideoEditor,815,1110},
  {PanelId::Physics,1110,1680},
  {PanelId::StageGenerator,1680,1870},
  {PanelId::AssetBrowser,1870,2330},
  {PanelId::Timeline,2330,2750},
  {PanelId::Diagnostics,2750,3220},
  dialogue_section,
  voice_section,
 };
}
// How far each band moves up once the hidden ones are taken out, and whether it
// is shown at all. A control belongs to the band its top edge falls in.
struct SectionPlacement { PanelId id=PanelId::Count; int top=0,bottom=0,offset=0; bool visible=true; };
inline std::vector<SectionPlacement> place_sections(const PanelLayout& layout,
                                                    const std::vector<PanelSection>& sections){
 std::vector<SectionPlacement> result;
 int removed=0;
 for(const auto& section:sections){
  const bool visible=layout.visible(section.id);
  result.push_back({section.id,section.top,section.bottom,-removed,visible});
  if(!visible)removed+=section.height();
 }
 return result;
}
// The height the window scrolls over once the hidden bands are gone.
inline int placed_height(const std::vector<SectionPlacement>& placements,int full_height){
 int removed=0;
 for(const auto& placement:placements)if(!placement.visible)removed+=placement.bottom-placement.top;
 return full_height>removed?full_height-removed:0;
}
// The band a control at this height belongs to, or nothing when it sits above
// the first band (the engine settings and project buttons, always shown).
inline const SectionPlacement* section_for(const std::vector<SectionPlacement>& placements,int y){
 for(const auto& placement:placements)if(y>=placement.top&&y<placement.bottom)return &placement;
 return nullptr;
}
}
