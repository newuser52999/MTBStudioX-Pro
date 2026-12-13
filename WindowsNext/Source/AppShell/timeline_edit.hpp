#pragma once
// Editing a timeline at the playhead: the arithmetic and the rules, apart from
// the window, so each edit can be checked without one.
#include "../Core/media_timeline.hpp"
#include <string>

namespace mtb::app::timeline_edit {
using sim_make::MediaClipKind;
using sim_make::MediaTimelineClip;

inline const wchar_t* kind_name(MediaClipKind kind){
 switch(kind){
  case MediaClipKind::Video:return L"Video";case MediaClipKind::Audio:return L"Audio";
  case MediaClipKind::Image:return L"Still";case MediaClipKind::Subtitle:return L"Caption";
 }
 return L"Clip";
}
// "12:03.250" for minutes and seconds, "1:02:03.250" past an hour.
inline std::wstring time_text(std::uint64_t ms){
 const auto hours=ms/3600000,minutes=(ms/60000)%60,seconds=(ms/1000)%60,rest=ms%1000;
 wchar_t text[40]{};
 if(hours)swprintf(text,40,L"%llu:%02llu:%02llu.%03llu",static_cast<unsigned long long>(hours),
                   static_cast<unsigned long long>(minutes),static_cast<unsigned long long>(seconds),
                   static_cast<unsigned long long>(rest));
 else swprintf(text,40,L"%llu:%02llu.%03llu",static_cast<unsigned long long>(minutes),
               static_cast<unsigned long long>(seconds),static_cast<unsigned long long>(rest));
 return text;
}
inline std::wstring describe(const MediaTimelineClip& clip){
 return std::to_wstring(clip.id)+L"  "+kind_name(clip.kind)+L"  track "+std::to_wstring(clip.track_id)+
        L"  "+time_text(clip.start_ms)+L" to "+time_text(clip.end_ms())+
        (clip.source_in_ms?L"  (from "+time_text(clip.source_in_ms)+L" into its source)":L"");
}
inline bool inside(const MediaTimelineClip& clip,std::uint64_t at){
 return at>clip.start_ms&&at<clip.end_ms();
}
inline std::uint64_t next_clip_id(const sim_make::MediaTimeline& timeline){
 std::uint64_t id=1;
 while(timeline.find(id))++id;
 return id;
}
enum class Edit { Split, MoveHere, TrimStart, TrimEnd, Remove };
inline const wchar_t* edit_name(Edit edit){
 switch(edit){
  case Edit::Split:return L"Split";case Edit::MoveHere:return L"Move";
  case Edit::TrimStart:return L"Trim start";case Edit::TrimEnd:return L"Trim end";
  case Edit::Remove:return L"Remove";
 }
 return L"";
}
// Applies one edit to clip `id` with the playhead at `at`. On refusal the
// timeline is unchanged and `why` says what to do instead. Session is the
// project session, or anything with its timeline editing calls.
template<class Session>
bool apply(Session& session,Edit edit,std::uint64_t id,std::uint64_t at,std::wstring& why){
 const auto* found=session.media_timeline().find(id);
 if(!found){why=L"Choose a clip in the list first.";return false;}
 const auto clip=*found;
 switch(edit){
  case Edit::Split:
   if(!inside(clip,at)){why=L"Move the playhead inside the clip to split it there.";return false;}
   if(!session.split_media_clip(id,at,next_clip_id(session.media_timeline()))){why=L"The clip could not be split there.";return false;}
   return true;
  case Edit::MoveHere:
   if(at==clip.start_ms){why=L"The clip already starts at the playhead.";return false;}
   if(!session.move_media_clip(id,at)){why=L"The clip cannot start there; the timeline is limited to 24 hours.";return false;}
   return true;
  case Edit::TrimStart:{
   if(!inside(clip,at)){why=L"Move the playhead inside the clip to trim its start to there.";return false;}
   const auto cut=at-clip.start_ms;
   if(!session.trim_media_clip(id,at,clip.source_in_ms+cut,clip.duration_ms-cut)){why=L"The clip could not be trimmed there.";return false;}
   return true;
  }
  case Edit::TrimEnd:
   if(!inside(clip,at)){why=L"Move the playhead inside the clip to trim its end to there.";return false;}
   if(!session.trim_media_clip(id,clip.start_ms,clip.source_in_ms,at-clip.start_ms)){why=L"The clip could not be trimmed there.";return false;}
   return true;
  case Edit::Remove:
   if(!session.remove_media_clip(id)){why=L"The clip could not be removed.";return false;}
   return true;
 }
 why=L"Unknown edit.";
 return false;
}
}
