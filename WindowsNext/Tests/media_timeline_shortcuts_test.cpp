#include "../Source/Core/media_timeline_shortcuts.hpp"
using namespace mtb::sim_make;
int main(){
 if(MediaTimelineShortcuts::resolve({'C',true,false,false})!=TimelineCommand::Copy)return 1;
 if(MediaTimelineShortcuts::resolve({'V',true,false,false})!=TimelineCommand::Paste)return 2;
 if(MediaTimelineShortcuts::resolve({'D',true,false,false})!=TimelineCommand::Duplicate)return 3;
 if(MediaTimelineShortcuts::resolve({'Z',true,false,false})!=TimelineCommand::Undo)return 4;
 if(MediaTimelineShortcuts::resolve({'Z',true,true,false})!=TimelineCommand::Redo)return 5;
 if(MediaTimelineShortcuts::resolve({'Y',true,false,false})!=TimelineCommand::Redo)return 6;
 if(MediaTimelineShortcuts::resolve({'A',true,false,false})!=TimelineCommand::SelectAll)return 7;
 if(MediaTimelineShortcuts::resolve({32,false,false,false})!=TimelineCommand::PlayPause)return 8;
 if(MediaTimelineShortcuts::resolve({46,false,false,false})!=TimelineCommand::DeleteSelection)return 9;
 if(MediaTimelineShortcuts::resolve({'S',false,false,false})!=TimelineCommand::SplitAtPlayhead)return 10;
 if(MediaTimelineShortcuts::resolve({187,true,false,false})!=TimelineCommand::ZoomIn)return 11;
 if(MediaTimelineShortcuts::resolve({189,true,false,false})!=TimelineCommand::ZoomOut)return 12;
 if(MediaTimelineShortcuts::resolve({'C',false,false,true})!=TimelineCommand::None)return 13;
 if(MediaTimelineShortcuts::resolve({'C',false,true,false})!=TimelineCommand::None)return 14;
 if(MediaTimelineShortcuts::resolve({'Q',true,false,false})!=TimelineCommand::None)return 15;
 return 0;
}