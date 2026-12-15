#pragma once
#include <cstdint>
namespace mtb::sim_make {
enum class TimelineCommand : std::uint8_t { None,PlayPause,Stop,DeleteSelection,Copy,Paste,Duplicate,Undo,Redo,SplitAtPlayhead,SelectAll,ZoomIn,ZoomOut };
struct TimelineKeyEvent {
 std::uint32_t key=0;
 bool control=false,shift=false,alt=false;
};
class MediaTimelineShortcuts final {
public:
 static constexpr std::uint32_t key_space=32,key_delete=46,key_insert=45,key_left_bracket=219,key_right_bracket=221;
 static constexpr std::uint32_t key_c='C',key_v='V',key_d='D',key_z='Z',key_y='Y',key_s='S',key_a='A',key_plus=187,key_minus=189;
 static TimelineCommand resolve(const TimelineKeyEvent& e) noexcept {
  if(e.alt)return TimelineCommand::None;
  if(e.control){
   if(e.key==key_c&&!e.shift)return TimelineCommand::Copy;
   if(e.key==key_v&&!e.shift)return TimelineCommand::Paste;
   if(e.key==key_d&&!e.shift)return TimelineCommand::Duplicate;
   if(e.key==key_z)return e.shift?TimelineCommand::Redo:TimelineCommand::Undo;
   if(e.key==key_y&&!e.shift)return TimelineCommand::Redo;
   if(e.key==key_a&&!e.shift)return TimelineCommand::SelectAll;
   if(e.key==key_plus||e.key==key_right_bracket)return TimelineCommand::ZoomIn;
   if(e.key==key_minus||e.key==key_left_bracket)return TimelineCommand::ZoomOut;
   return TimelineCommand::None;
  }
  if(e.shift)return TimelineCommand::None;
  if(e.key==key_space)return TimelineCommand::PlayPause;
  if(e.key==key_delete||e.key==key_insert)return TimelineCommand::DeleteSelection;
  if(e.key==key_s)return TimelineCommand::SplitAtPlayhead;
  return TimelineCommand::None;
 }
};
} // namespace mtb::sim_make
