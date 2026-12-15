#pragma once
#include "media_timeline_shortcuts.hpp"
#include "media_timeline_clipboard.hpp"
#include "media_timeline_edit_history.hpp"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>
#include <limits>
namespace mtb::sim_make {
struct TimelineCommandCallbacks {
 std::function<bool()> play_pause,stop,split_at_playhead,select_all,zoom_in,zoom_out;
};
class MediaTimelineCommandDispatcher final {
 MediaTimeline& timeline_;const AssetCatalog& assets_;MediaTimelineSelection& selection_;
 MediaTimelineClipboard& clipboard_;MediaTimelineEditHistory& history_;
 TimelineCommandCallbacks callbacks_;
 bool erase_selection(){
  if(selection_.size()==0U)return false;
  const auto ids=selection_.ids();
  const bool changed=history_.execute(timeline_,assets_,[&]{bool ok=true;for(auto id:ids)ok=timeline_.remove(id)&&ok;return ok;});
  if(changed)selection_.clear();return changed;
 }
 bool duplicate(){
  if(!clipboard_.copy(timeline_,selection_))return false;
  std::uint64_t destination=0;
  for(auto id:selection_.ids()){const auto* c=timeline_.find(id);if(!c)return false;destination=(std::max)(destination,c->end_ms());}
  return history_.execute(timeline_,assets_,[&]{return clipboard_.paste(timeline_,assets_,destination,&selection_);});
 }
public:
 MediaTimelineCommandDispatcher(MediaTimeline& timeline,const AssetCatalog& assets,
  MediaTimelineSelection& selection,MediaTimelineClipboard& clipboard,
  MediaTimelineEditHistory& history,TimelineCommandCallbacks callbacks={})
  :timeline_(timeline),assets_(assets),selection_(selection),clipboard_(clipboard),history_(history),callbacks_(std::move(callbacks)){}
 bool dispatch(TimelineCommand command,std::uint64_t playhead_ms=0U){
  switch(command){
   case TimelineCommand::None:return false;
   case TimelineCommand::Copy:return clipboard_.copy(timeline_,selection_);
   case TimelineCommand::Paste:return history_.execute(timeline_,assets_,[&]{return clipboard_.paste(timeline_,assets_,playhead_ms,&selection_);});
   case TimelineCommand::Duplicate:return duplicate();
   case TimelineCommand::DeleteSelection:return erase_selection();
   case TimelineCommand::Undo:{const bool ok=history_.undo(timeline_,assets_);if(ok)selection_.clear();return ok;}
   case TimelineCommand::Redo:{const bool ok=history_.redo(timeline_,assets_);if(ok)selection_.clear();return ok;}
   case TimelineCommand::PlayPause:return callbacks_.play_pause&&callbacks_.play_pause();
   case TimelineCommand::Stop:return callbacks_.stop&&callbacks_.stop();
   case TimelineCommand::SplitAtPlayhead:{
    if(selection_.size()!=1U)return callbacks_.split_at_playhead&&callbacks_.split_at_playhead();
    const auto source_id=selection_.ids().front();
    std::uint64_t new_id=1U;
    for(const auto& clip:timeline_.clips()){
     if(clip.id==(std::numeric_limits<std::uint64_t>::max)())return false;
     new_id=(std::max)(new_id,clip.id+1U);
    }
    const bool ok=history_.execute(timeline_,assets_,[&]{return timeline_.split(source_id,playhead_ms,new_id,assets_);});
    if(ok){selection_.clear();selection_.select(source_id,timeline_,true);selection_.select(new_id,timeline_,true);}
    return ok;
   }
   case TimelineCommand::SelectAll:
    selection_.clear();for(const auto& clip:timeline_.clips())if(!selection_.select(clip.id,timeline_,true))return false;return !selection_.ids().empty();
   case TimelineCommand::ZoomIn:return callbacks_.zoom_in&&callbacks_.zoom_in();
   case TimelineCommand::ZoomOut:return callbacks_.zoom_out&&callbacks_.zoom_out();
  }
  return false;
 }
 bool handle_key(const TimelineKeyEvent& event,std::uint64_t playhead_ms=0U){
  return dispatch(MediaTimelineShortcuts::resolve(event),playhead_ms);
 }
};
} // namespace mtb::sim_make
