// The studio layout (Source/AppShell/studio_layout.hpp).
#include "../Source/AppShell/studio_layout.hpp"
#include <cassert>
#include <set>
using namespace mtb::app;
using namespace mtb::app::studio;
int main(){
 const auto sections=window_sections();
 // Three columns at the default size; the inspector goes first when narrow.
 auto f=frame(1200,860);
 assert(f.nav.x==0&&f.nav.width==nav_width&&f.content.x==nav_width&&f.content.width==1200-nav_width-inspector_width);
 assert(f.inspector.width==inspector_width&&f.inspector.x+f.inspector.width==1200);
 auto narrow=frame(900,600);
 assert(narrow.inspector.width==0&&narrow.content.width==900-nav_width);
 assert(frame(700,600).content.width==content_width);                     // never narrower than the panels
 assert(frame(-5,-5).content.width==content_width&&frame(-5,-5).nav.height==0);
 assert(default_window_width>=nav_width+content_width+inspector_width);
 // Pages: the Dashboard, then each panel band, each once.
 const auto list=pages(sections);
 assert(list.size()==sections.size()+1&&list.front().dashboard);
 std::set<unsigned> seen;
 for(std::size_t i=1;i<list.size();++i){assert(!list[i].dashboard&&list[i].panel==sections[i-1].id);seen.insert(static_cast<unsigned>(list[i].panel));}
 assert(seen.size()==sections.size());
 assert(std::wstring(page_title(list.front()))==L"Dashboard");
 for(const auto& s:sections)assert(*tile_note(s.id));                     // every tile says what it holds
 // The settings header shows on every page, shifted into the middle column.
 const Page dash{true,PanelId::Count};
 auto header=place(20,40,nullptr,dash,f,0);
 assert(header.visible&&header.x==nav_width+20&&header.y==40);
 assert(place(20,40,nullptr,list[3],f,25).y==15);                          // scrolls with the page
 // A band's controls show only on their own page, moved up under the header.
 const auto& stage=*std::find_if(sections.begin(),sections.end(),[](const auto& s){return s.id==PanelId::StageGenerator;});
 const Page stage_page{false,PanelId::StageGenerator};
 auto c=place(30,stage.top+12,&stage,stage_page,f,0);
 assert(c.visible&&c.x==nav_width+30&&c.y==header_height+12);
 assert(!place(30,stage.top+12,&stage,dash,f,0).visible);
 assert(!place(30,stage.top+12,&stage,Page{false,PanelId::Timeline},f,0).visible);
 assert(section_of(sections,stage.top)==&stage&&section_of(sections,stage.bottom-1)==&stage);
 assert(section_of(sections,10)==nullptr&&section_of(sections,sections.back().bottom)==nullptr);
 // Save/load belong to the project settings. The first page control must
 // clear the connectivity combo at y=140, even on short windows.
 assert(section_of(sections,245)->id==PanelId::Performance);
 assert(section_of(sections,275)->id==PanelId::AudioEditor);
 assert(header_height>=140+24);
 // Use the actual Classic positions for the list, speech row and fighters.
 const auto* lines=section_of(sections,3255);
 const auto* voices=section_of(sections,3422);
 const auto* fighters=section_of(sections,1450);
 assert(lines&&lines->id==PanelId::TextEditor);
 assert(voices&&voices->id==PanelId::VoiceGenerator&&section_of(sections,3452)==voices);
 assert(fighters&&fighters->id==PanelId::Physics);
 for(const auto& page:list){
  const auto line=place(20,3255,lines,page,f,0);
  const auto voice=place(20,3422,voices,page,f,0);
  const auto status=place(20,3452,voices,page,f,0);
  const bool shared=page.panel==PanelId::TextEditor||page.panel==PanelId::VoiceGenerator;
  assert(line.visible==shared&&voice.visible==shared&&status.visible==shared);
  assert(place(20,1450,fighters,page,f,0).visible==(page.panel==PanelId::Physics));
  if(!shared)continue;
  if(page.panel==PanelId::VoiceGenerator)assert(status.y+30<=line.y);
  else assert(line.y+100<=voice.y);
  assert(content_height(page,sections,f)>=std::max(line.y+100,status.y+30));
  assert(place(20,3422,voices,page,f,17).y==voice.y-17);
 }
 // Content height covers the page; the dashboard covers every tile.
 assert(content_height(stage_page,sections,f)==header_height+stage.height()+20);
 const auto last=tile(f,sections.size()-1,0);
 assert(content_height(dash,sections,f)==last.y+last.height+20);
 // Tiles do not overlap and stay inside the middle column.
 for(std::size_t i=0;i<sections.size();++i){
  const auto a=tile(f,i,0);
  assert(a.x>=f.content.x&&a.x+a.width<=f.content.x+f.content.width);
  assert(a.y>=header_height);
  for(std::size_t j=i+1;j<sections.size();++j){
   const auto b=tile(f,j,0);
   assert(a.x+a.width<=b.x||b.x+b.width<=a.x||a.y+a.height<=b.y||b.y+b.height<=a.y);
  }
 }
 // Workspace entries stack without overlapping and fit the list column.
 for(std::size_t i=0;i<list.size();++i){
  const auto r=nav_item(i);
  assert(r.x>=0&&r.x+r.width<=nav_width);
  if(i)assert(r.y>=nav_item(i-1).y+nav_item(i-1).height);
 }
 assert((Page{false,PanelId::Timeline}==Page{false,PanelId::Timeline})&&!(dash==stage_page));
 return 0;
}
