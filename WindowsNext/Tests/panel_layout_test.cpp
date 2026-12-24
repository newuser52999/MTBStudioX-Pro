#include "../Source/AppShell/panel_layout.hpp"
#include <cassert>
#include <sstream>
#include <string>
int main(){
 using namespace mtb::app;

 // The window opens with every panel in a place of its own.
 PanelLayout layout;
 assert(layout.visible_count()==panel_count&&panel_count==16);
 for(unsigned i=0;i<panel_count;++i){
  const auto id=static_cast<PanelId>(i);
  assert(layout.visible(id)&&std::wstring(panel_title(id)).size()>2);
 }
 assert(layout.panel(PanelId::ScenePreview).dock==Dock::Centre);
 assert(layout.panel(PanelId::Timeline).dock==Dock::Bottom);
 PanelId showing=PanelId::Count;
 assert(!layout.fullscreen(showing));

 // Showing and hiding, one at a time or all at once.
 assert(layout.set_visible(PanelId::CodeEditor,false)&&!layout.visible(PanelId::CodeEditor));
 assert(layout.visible_count()==panel_count-1);
 layout.hide_all();
 assert(layout.visible_count()==0);
 layout.show_all();
 assert(layout.visible_count()==panel_count);
 assert(!layout.set_visible(PanelId::Count,false));

 // Docking keeps the panel's place; a bad dock or order is refused.
 assert(layout.dock(PanelId::Diagnostics,Dock::Right,5));
 assert(layout.panel(PanelId::Diagnostics).dock==Dock::Right&&layout.panel(PanelId::Diagnostics).order==5);
 assert(!layout.dock(PanelId::Diagnostics,Dock::Count,0));
 assert(!layout.dock(PanelId::Diagnostics,Dock::Right,panel_count));
 assert(layout.panel(PanelId::Diagnostics).dock==Dock::Right);

 // Detaching a panel puts it on the desktop, and shows it if it was hidden.
 assert(layout.set_visible(PanelId::AudioEditor,false));
 assert(layout.detach(PanelId::AudioEditor,{2200,300,800,500}));
 assert(layout.visible(PanelId::AudioEditor));
 assert(layout.panel(PanelId::AudioEditor).dock==Dock::Floating);
 assert(layout.panel(PanelId::AudioEditor).floating.x==2200);
 assert(!layout.detach(PanelId::AudioEditor,{0,0,10,10})); // too small to grab

 // One panel at a time fills the window, and hiding it ends that.
 assert(layout.set_fullscreen(PanelId::ScenePreview)&&layout.fullscreen(showing)&&showing==PanelId::ScenePreview);
 assert(layout.set_fullscreen(PanelId::Timeline)&&layout.fullscreen(showing)&&showing==PanelId::Timeline);
 assert(layout.set_visible(PanelId::Timeline,false)&&!layout.fullscreen(showing));
 assert(layout.set_visible(PanelId::Timeline,true));

 // Two screens: a panel on the second one stays where it is.
 const std::vector<Screen> two{{{0,0,1920,1040},true},{{1920,0,1920,1040},false}};
 assert(layout.fit_to_screens(two)==0);
 assert(layout.panel(PanelId::AudioEditor).floating.x==2200);

 // With that screen gone, it comes back onto the remaining one.
 const std::vector<Screen> one{{{0,0,1920,1040},true}};
 assert(layout.fit_to_screens(one)==1);
 const auto moved=layout.panel(PanelId::AudioEditor).floating;
 assert(moved.x>=0&&moved.right()<=1920&&moved.y>=0&&moved.bottom()<=1040);
 assert(layout.fit_to_screens(one)==0); // already home
 assert(layout.fit_to_screens({})==0);  // no screens reported: leave it alone

 // A panel hanging off the edge but still reachable is left where it is.
 assert(layout.detach(PanelId::Physics,{1800,900,640,420}));
 assert(layout.fit_to_screens(one)==0&&layout.panel(PanelId::Physics).floating.x==1800);

 // A panel larger than the screen is brought within it.
 assert(layout.detach(PanelId::Rendering,{5000,5000,3000,2000}));
 assert(layout.fit_to_screens(one)==1);
 const auto shrunk=layout.panel(PanelId::Rendering).floating;
 assert(shrunk.width<=1920&&shrunk.height<=1040&&shrunk.x>=0&&shrunk.y>=0);

 // Saving and opening again gives the same arrangement.
 std::ostringstream out;
 assert(layout.set_fullscreen(PanelId::CodeEditor)&&layout.save(out));
 PanelLayout reopened;
 std::istringstream in(out.str());
 assert(PanelLayout::load(in,reopened));
 assert(reopened.fullscreen(showing)&&showing==PanelId::CodeEditor);
 for(unsigned i=0;i<panel_count;++i){
  const auto id=static_cast<PanelId>(i);
  assert(reopened.visible(id)==layout.visible(id));
  assert(reopened.panel(id).dock==layout.panel(id).dock);
  assert(reopened.panel(id).order==layout.panel(id).order);
  assert(reopened.panel(id).floating.x==layout.panel(id).floating.x);
  assert(reopened.panel(id).floating.width==layout.panel(id).floating.width);
 }

 // A damaged or foreign file leaves the arrangement alone.
 auto refuses=[](const std::string& text){
  PanelLayout kept;
  assert(kept.set_visible(PanelId::Diagnostics,false));
  std::istringstream bad(text);
  const bool loaded=PanelLayout::load(bad,kept);
  return !loaded&&!kept.visible(PanelId::Diagnostics);
 };
 assert(refuses(""));
 assert(refuses("MTB_PANELS_9 16 16\n"));
 assert(refuses("MTB_PANELS_1 4 16\n"));
 assert(refuses("MTB_PANELS_1 16 99\n"));
 {
  std::string truncated=out.str();
  truncated.resize(truncated.size()/2);
  assert(refuses(truncated));
 }
 {
  // a dock number from a later version, and a panel too small to use
  std::istringstream good(out.str());
  std::string first;std::getline(good,first);
  assert(refuses(first+"\n1 9 0 0 0 640 420\n"));
  assert(refuses(first+"\n1 0 0 0 0 4 4\n"));
 }
 // Fullscreen on a hidden panel would open an empty window.
 {
  PanelLayout hidden=PanelLayout::standard();
  assert(hidden.set_visible(PanelId::Timeline,false));
  std::ostringstream saved;
  assert(hidden.save(saved));
  auto text=saved.str();
  text.replace(0,text.find('\n'),std::string(PanelLayout::format)+" 16 10");
  assert(refuses(text));
 }

 // The standard arrangement is always available again.
 auto fresh=PanelLayout::standard();
 assert(fresh.visible_count()==panel_count&&!fresh.fullscreen(showing));
}
