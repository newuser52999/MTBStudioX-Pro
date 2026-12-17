#pragma once
#include "media_timeline_audio_sync.hpp"
#include "media_timeline_video_sync.hpp"
namespace mtb::sim_make {
// Coordinates both output paths from one authoritative project playhead.
// Call update once per editor/runtime tick; sinks retain their own backend state.
struct MediaTimelineAvUpdate {
 bool audio_ok=true;
 bool video_ok=true;
 bool ok()const noexcept{return audio_ok&&video_ok;}
};
class MediaTimelineAvSync final {
 MediaTimelineAudioSync audio_;
 MediaTimelineVideoSync video_;
public:
 MediaTimelineAvUpdate update(const MediaTimelinePlayback& playback,
                              MediaAudioSink& audio_sink,MediaVideoSink& video_sink){
  MediaTimelineAvUpdate result;
  result.audio_ok=audio_.update(playback,audio_sink);
  result.video_ok=video_.update(playback,video_sink);
  return result;
 }
 void stop(MediaAudioSink& audio_sink,MediaVideoSink& video_sink)noexcept{
  audio_.stop_all(audio_sink);video_.close_all(video_sink);
 }
 std::size_t active_audio_count()const{return audio_.active_count();}
 std::size_t active_video_count()const{return video_.active_count();}
};
} // namespace mtb::sim_make
