#include "../Source/Core/media_timeline_selection.hpp"
using namespace mtb::sim_make;
int main(){
 AssetCatalog assets; MediaTimeline timeline;
 if(!timeline.add({1,1,0,MediaClipKind::Subtitle,1000,0,500,"one"},assets))return 1;
 if(!timeline.add({2,1,0,MediaClipKind::Subtitle,2000,0,500,"two"},assets))return 2;
 MediaTimelineSelection selection;
 if(!selection.select(1,timeline)||!selection.select(2,timeline,true)||selection.size()!=2U)return 3;
 if(!selection.selected(1)||!selection.selected(2)||selection.select(99,timeline,true))return 4;
 if(!selection.move_by(timeline,assets,500)||timeline.find(1)->start_ms!=1500U||timeline.find(2)->start_ms!=2500U)return 5;
 if(selection.move_by(timeline,assets,-2000)||timeline.find(1)->start_ms!=1500U||timeline.find(2)->start_ms!=2500U)return 6;
 if(!selection.trim_end_by(timeline,assets,-100)||timeline.find(2)->duration_ms!=400U)return 10;
 if(selection.trim_end_by(timeline,assets,-500)||timeline.find(2)->duration_ms!=400U)return 11;
 if(!selection.toggle(1,timeline)||selection.selected(1)||selection.size()!=1U)return 7;
 if(!selection.select(1,timeline)||selection.size()!=1U||!selection.selected(1))return 8;
 selection.clear();if(selection.size()!=0U)return 9;
 return 0;
}