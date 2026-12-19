#include "../Source/Core/media_timeline_drag_controller.hpp"
using namespace mtb::sim_make;
int main(){
 AssetCatalog assets;MediaTimeline timeline;
 if(!timeline.add({7,1,0,MediaClipKind::Subtitle,1000,0,4000,"caption"},assets))return 1;
 MediaTimelineViewport view;if(!view.configure(1000.0,100.0,0U))return 2;
 MediaTimelineDragController drag;
 if(!drag.begin(view,*timeline.find(7),250.0,100U))return 3;
 if(!drag.update(view,350.0,timeline,assets)||timeline.find(7)->start_ms!=2000U)return 4;
 drag.cancel();if(drag.active())return 5;
 if(!drag.begin(view,*timeline.find(7),200.0,100U))return 6;
 if(!drag.update(view,250.0,timeline,assets))return 7;
 const auto* trimmed=timeline.find(7);
 if(!trimmed||trimmed->start_ms!=2500U||trimmed->source_in_ms!=500U||trimmed->duration_ms!=3500U)return 8;
 drag.cancel();
 if(!drag.begin(view,*timeline.find(7),250.0,100U))return 15;
 if(!drag.update(view,200.0,timeline,assets))return 16;
 const auto* extended=timeline.find(7);
 if(!extended||extended->start_ms!=2000U||extended->source_in_ms!=0U||extended->duration_ms!=4000U)return 17;
 // Extending before the beginning of the source must fail without mutation.
 drag.cancel();
 if(!drag.begin(view,*timeline.find(7),200.0,100U))return 18;
 if(drag.update(view,190.0,timeline,assets))return 19;
 if(timeline.find(7)->start_ms!=2000U||timeline.find(7)->source_in_ms!=0U||timeline.find(7)->duration_ms!=4000U)return 20;
 drag.cancel();
 if(!drag.begin(view,*timeline.find(7),596.0,100U))return 9;
 if(!drag.update(view,646.0,timeline,assets))return 10;
 const auto* right=timeline.find(7);
 if(!right||right->start_ms!=2000U||right->duration_ms!=4500U||right->source_in_ms!=0U)return 11;
 drag.cancel();
 if(drag.update(view,700.0,timeline,assets))return 12;
 if(drag.begin(view,*timeline.find(7),-1.0,100U))return 13;
 if(drag.begin(view,*timeline.find(7),300.0,0U))return 14;
 return 0;
}