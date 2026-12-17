#include "../Source/Core/media_timeline_clipboard.hpp"
#include "../Source/Core/media_timeline_edit_history.hpp"
#include <limits>
using namespace mtb::sim_make;
int main(){
 AssetCatalog assets;MediaTimeline timeline;
 if(!timeline.add({10,1,0,MediaClipKind::Subtitle,1000,0,500,"first"},assets))return 1;
 if(!timeline.add({20,1,0,MediaClipKind::Subtitle,2000,0,750,"second"},assets))return 2;
 MediaTimelineSelection selection;
 if(!selection.select(10,timeline)||!selection.select(20,timeline,true))return 3;
 MediaTimelineClipboard clipboard;
 if(!clipboard.copy(timeline,selection)||clipboard.size()!=2U)return 4;
 MediaTimelineEditHistory history;
 if(!history.execute(timeline,assets,[&]{return clipboard.paste(timeline,assets,5000U,&selection);}))return 5;
 if(timeline.size()!=4U||selection.size()!=2U||selection.selected(10)||selection.selected(20))return 6;
 const auto* first=timeline.find(selection.ids()[0]);
 const auto* second=timeline.find(selection.ids()[1]);
 if(!first||!second||first->start_ms!=5000U||second->start_ms!=6000U)return 7;
 if(first->id==10U||first->id==20U||second->id==10U||second->id==20U)return 8;
 if(first->text!="first"||second->text!="second")return 9;
 if(!history.undo(timeline,assets)||timeline.size()!=2U)return 10;
 if(!history.redo(timeline,assets)||timeline.size()!=4U)return 11;
 if(!clipboard.paste(timeline,assets,8000U)||timeline.size()!=6U)return 12;
 if(clipboard.paste(timeline,assets,(std::numeric_limits<std::uint64_t>::max)()))return 13;
 clipboard.clear();if(!clipboard.empty()||clipboard.size()!=0U)return 14;
 // Clearing the clipboard does not clear the independently owned selection.
 if(!clipboard.copy(timeline,selection)||clipboard.size()!=2U)return 15;
 selection.clear();clipboard.clear();
 if(clipboard.copy(timeline,selection)||!clipboard.empty())return 16;
 return 0;
}