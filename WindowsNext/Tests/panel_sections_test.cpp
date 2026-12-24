#include "../Source/AppShell/panel_sections.hpp"
#include <algorithm>
#include <cassert>
#include <set>
int main(){
 using namespace mtb::app;
 const auto sections=window_sections();

 // The bands run down the window in order, without gaps or overlaps, and no
 // panel owns two of them.
 std::set<unsigned> seen;
 for(std::size_t i=0;i<sections.size();++i){
  assert(sections[i].height()>0);
  assert(seen.insert(static_cast<unsigned>(sections[i].id)).second);
  if(i)assert(sections[i].top==sections[i-1].bottom);
 }
 const int full_height=sections.back().bottom;

 PanelLayout layout;
 auto placed=place_sections(layout,sections);
 assert(placed.size()==sections.size());
 for(const auto& placement:placed)assert(placement.visible&&placement.offset==0);
 assert(placed_height(placed,full_height)==full_height);

 // Hiding a band moves everything below it up by exactly its height.
 const auto timeline=*std::find_if(sections.begin(),sections.end(),
  [](const PanelSection& s){return s.id==PanelId::Timeline;});
 assert(layout.set_visible(PanelId::Physics,false));
 placed=place_sections(layout,sections);
 const auto physics=*std::find_if(sections.begin(),sections.end(),
  [](const PanelSection& s){return s.id==PanelId::Physics;});
 for(const auto& placement:placed){
  if(placement.id==PanelId::Physics){assert(!placement.visible);continue;}
  assert(placement.offset==(placement.top>=physics.bottom?-physics.height():0));
 }
 assert(placed_height(placed,full_height)==full_height-physics.height());

 // A control is found in the band it sits in, and the top of the window has none.
 const auto* found=section_for(placed,timeline.top+10);
 assert(found&&found->id==PanelId::Timeline);
 assert(!section_for(placed,0));
 assert(!section_for(placed,full_height+10));

 // Hiding everything leaves only the part above the first band.
 layout.hide_all();
 placed=place_sections(layout,sections);
 for(const auto& placement:placed)assert(!placement.visible);
 assert(placed_height(placed,full_height)==sections.front().top);

 // And showing everything again puts it all back.
 layout.show_all();
 placed=place_sections(layout,sections);
 assert(placed_height(placed,full_height)==full_height);
 for(const auto& placement:placed)assert(placement.offset==0);
}
