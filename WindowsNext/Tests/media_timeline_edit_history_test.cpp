#include "../Source/Core/media_timeline_edit_history.hpp"
using namespace mtb::sim_make;
int main(){
 AssetCatalog assets;MediaTimeline timeline;
 if(!timeline.add({7,1,0,MediaClipKind::Subtitle,1000,0,4000,"caption"},assets))return 1;
 MediaTimelineEditHistory history(2U);
 if(history.execute(timeline,assets,[&]{timeline.move(7,9000,assets);return false;}))return 21;
 if(timeline.find(7)->start_ms!=1000U||history.undo_count()!=0U)return 22;
 const auto gesture_before=timeline.clips();
 if(!timeline.move(7,1500,assets))return 23;
 if(!history.record(gesture_before,timeline.clips())||history.undo_count()!=1U)return 24;
 if(!history.undo(timeline,assets)||timeline.find(7)->start_ms!=1000U)return 25;
 if(!history.redo(timeline,assets)||timeline.find(7)->start_ms!=1500U)return 26;
 if(history.record(timeline.clips(),timeline.clips()))return 27;
 history.clear();
 if(timeline.find(7)->start_ms!=1500U||history.undo_count()!=0U||history.redo_count()!=0U)return 28;
 if(!history.execute(timeline,assets,[&]{return timeline.move(7,2000,assets);}))return 2;
 if(timeline.find(7)->start_ms!=2000U||history.undo_count()!=1U)return 3;
 if(!history.undo(timeline,assets)||timeline.find(7)->start_ms!=1500U||history.redo_count()!=1U)return 4;
 if(!history.redo(timeline,assets)||timeline.find(7)->start_ms!=2000U)return 5;
 if(!history.execute(timeline,assets,[&]{return timeline.trim(7,2500,500,3500,assets);}))return 6;
 if(!history.undo(timeline,assets)||timeline.find(7)->start_ms!=2000U||timeline.find(7)->source_in_ms!=0U)return 7;
 if(!history.redo(timeline,assets)||timeline.find(7)->source_in_ms!=500U)return 8;
 if(!history.execute(timeline,assets,[&]{return timeline.remove(7);})||timeline.find(7))return 9;
 if(!history.undo(timeline,assets)||!timeline.find(7))return 10;
 if(!history.execute(timeline,assets,[&]{return timeline.move(7,3000,assets);}))return 11;
 if(history.redo(timeline,assets)||timeline.find(7)->start_ms!=3000U)return 12;
 if(!history.execute(timeline,assets,[&]{return timeline.move(7,3500,assets);}))return 13;
 if(!history.execute(timeline,assets,[&]{return timeline.move(7,4000,assets);}))return 14;
 if(history.undo_count()!=2U)return 15;
 if(!history.undo(timeline,assets)||timeline.find(7)->start_ms!=3500U)return 16;
 if(!history.undo(timeline,assets)||timeline.find(7)->start_ms!=3000U)return 17;
 if(history.undo(timeline,assets))return 18;
 // Invalid snapshots must not partially replace the live timeline.
 auto invalid=timeline.clips();invalid.push_back(invalid.front());
 if(timeline.replace_all(invalid,assets)||timeline.size()!=1U)return 19;
 history.clear();if(history.undo_count()||history.redo_count())return 20;
 return 0;
}