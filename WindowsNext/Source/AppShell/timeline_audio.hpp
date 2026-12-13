#pragma once
#include "../Core/media_timeline.hpp"
#include "../Core/media_timeline_audio_preview.hpp"
#include <unordered_set>

namespace mtb::app {
// Feeds the timeline audio preview with the project's clips. Use it on the thread
// that renders the mixer, and destroy it before the mixer.
class TimelineAudio {
 mtb::audio::MediaTimelineAudioPreview preview_;
 std::unordered_set<std::uint64_t> loaded_,failed_;
 std::filesystem::path root_;
public:
 explicit TimelineAudio(mtb::audio::AudioMixer& mixer):preview_(mixer){}
 // Resolve active recordings lazily. WAV playback never enters the
 // whole-file loader. Keep it for compressed codecs and in-memory projects.
 template<class Loader>
 bool update(const mtb::sim_make::MediaTimeline& timeline,const mtb::sim_make::MediaTimelinePlayback& clock,Loader load){
  if(root_!=timeline.audio_root()){reset();root_=timeline.audio_root();}
  if(clock.playing())for(const auto* clip:clock.active_clips()){
   if(clip->kind!=mtb::sim_make::MediaClipKind::Audio)continue;
   const auto id=clip->asset_id;
   if(!id||loaded_.count(id)||failed_.count(id))continue;
   const auto wav=timeline.wav_path(id);
   mtb::audio::DecodedWav decoded;
   const bool ok=wav.empty()?(load(id,decoded)&&preview_.add_asset(id,std::move(decoded)))
                            :preview_.add_stream(id,wav);
   (ok?loaded_:failed_).insert(id);
  }
  return preview_.update(clock);
 }
 std::size_t stream_count()const{return preview_.stream_count();}
 // Silences the preview; the next update starts the clips again. Call before an
 // output device change or anything else that stops the mixer's voices.
 void stop()noexcept{preview_.stop();}
 // Call when the project is replaced.
 void reset()noexcept{preview_.reset();loaded_.clear();failed_.clear();root_.clear();}
};
}
