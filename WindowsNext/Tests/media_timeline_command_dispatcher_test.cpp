#include "../Source/Core/media_timeline_command_dispatcher.hpp"
using namespace mtb::sim_make;
int main(){
 AssetCatalog assets;MediaTimeline timeline;
 if(!timeline.add({1,1,0,MediaClipKind::Subtitle,1000,0,500,"one"},assets))return 1;
 if(!timeline.add({2,1,0,MediaClipKind::Subtitle,2000,0,500,"two"},assets))return 2;
 MediaTimelineSelection selection;MediaTimelineClipboard clipboard;MediaTimelineEditHistory history;
 int play=0,zoom=0,split=0;
 TimelineCommandCallbacks cb;cb.play_pause=[&]{++play;return true;};cb.zoom_in=[&]{++zoom;return true;};cb.split_at_playhead=[&]{++split;return true;};
 MediaTimelineCommandDispatcher commands(timeline,assets,selection,clipboard,history,cb);
 if(!commands.handle_key({'A',true,false,false})||selection.size()!=2U)return 3;
 if(!commands.handle_key({'C',true,false,false})||clipboard.size()!=2U)return 4;
 if(!commands.handle_key({'V',true,false,false},5000U)||timeline.size()!=4U||selection.size()!=2U)return 5;
 if(!commands.dispatch(TimelineCommand::Undo)||timeline.size()!=2U)return 6;
 if(!commands.dispatch(TimelineCommand::Redo)||timeline.size()!=4U)return 7;
 if(!commands.dispatch(TimelineCommand::Duplicate)||timeline.size()!=6U||selection.size()!=2U)return 8;
 if(!commands.dispatch(TimelineCommand::DeleteSelection)||timeline.size()!=4U||selection.size()!=0U)return 9;
 if(!commands.dispatch(TimelineCommand::PlayPause)||!commands.dispatch(TimelineCommand::ZoomIn)||!commands.dispatch(TimelineCommand::SplitAtPlayhead)||play!=1||zoom!=1||split!=1)return 10;
 if(commands.dispatch(TimelineCommand::Stop))return 11;
 if(!selection.select(1,timeline)||!commands.handle_key({46,false,false,false})||timeline.size()!=3U)return 12;
 return 0;
}