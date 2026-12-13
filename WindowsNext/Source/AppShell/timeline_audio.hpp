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
public:
 explicit TimelineAudio(mtb::audio::AudioMixer& mixer):preview_(mixer){}
 // Call after every transport action and clock advance. load(asset_id, decoded)
 // decodes one project asset; each asset is tried once per project. Returns false
 // when a clip that should be sounding could not start or seek.
 template<class Loader>
 bool update(const mtb::sim_make::MediaTimeline& timeline,const mtb::sim_make::MediaTimelinePlayback& clock,Loader load){
  if(clock.playing())for(const auto& clip:timeline.clips()){
   if(clip.kind!=mtb::sim_make::MediaClipKind::Audio||!clip.asset_id||loaded_.count(clip.asset_id)||failed_.count(clip.asset_id))continue;
   mtb::audio::DecodedWav decoded;
   if(load(clip.asset_id,decoded)&&preview_.add_asset(clip.asset_id,std::move(decoded)))loaded_.insert(clip.asset_id);
   else failed_.insert(clip.asset_id);
  }
  return preview_.update(clock);
 }
 // Silences the preview; the next update starts the clips again. Call before an
 // output device change or anything else that stops the mixer's voices.
 void stop()noexcept{preview_.stop();}
 // Call when the project is replaced.
 void reset()noexcept{preview_.reset();loaded_.clear();failed_.clear();}
};
}
