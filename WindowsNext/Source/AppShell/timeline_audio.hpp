#pragma once
#include "../Core/media_timeline.hpp"
#include "../Core/media_timeline_audio_preview.hpp"
#include <unordered_map>
#include <unordered_set>

namespace mtb::app {
// Feeds the timeline audio preview with the project's clips. Use it on the thread
// that renders the mixer, and destroy it before the mixer.
class TimelineAudio {
 mtb::audio::MediaTimelineAudioPreview preview_;
 std::unordered_map<std::uint64_t,sim_make::TimelineAudioSourcePtr> attempted_;
 std::filesystem::path root_;
 std::unordered_set<std::uint64_t> failed_assets_;
 std::uint64_t seek_revision_=0;
 // Retry failed streams and decodes at transport boundaries, without dropping
 // healthy streams or probing the filesystem on each timer tick.
 void retry_missing()noexcept{
  for(auto id:failed_assets_)attempted_.erase(id);
  failed_assets_.clear();
 }
public:
 explicit TimelineAudio(mtb::audio::AudioMixer& mixer):preview_(mixer){}
 // Resolve active recordings lazily. WAV playback never enters the
 // whole-file loader. Keep it for compressed codecs and in-memory projects.
 template<class Loader>
 bool update(const mtb::sim_make::MediaTimeline& timeline,const mtb::sim_make::MediaTimelinePlayback& clock,Loader load){
  if(root_!=timeline.audio_root()){reset();root_=timeline.audio_root();}
  if(!clock.playing()||seek_revision_!=clock.seek_revision())retry_missing();
  seek_revision_=clock.seek_revision();
  if(!clock.playing())return preview_.update(clock);
  const auto clips=clock.active_clips();
  // A delete/reimport can reuse an asset ID within the same project.
  // Invalidate before starting any voices so overlapping clips restart together.
  for(const auto* clip:clips){
   if(clip->kind!=mtb::sim_make::MediaClipKind::Audio)continue;
   const auto old=attempted_.find(clip->asset_id);
   if(old!=attempted_.end()&&old->second!=timeline.audio_source(clip->asset_id)){
    preview_.reset();attempted_.clear();failed_assets_.clear();break;
   }
  }
  for(const auto* clip:clips){
   if(clip->kind!=mtb::sim_make::MediaClipKind::Audio)continue;
   const auto id=clip->asset_id;
   if(!id||attempted_.count(id))continue;
   const auto source=timeline.audio_source(id);
   if(!source)continue;
   const auto wav=timeline.wav_path(id);
   mtb::audio::DecodedWav decoded;
   const bool ready=wav.empty()
    ? load(id,decoded)&&preview_.add_asset(id,std::move(decoded))
    : preview_.add_stream(id,wav);
   if(!ready)failed_assets_.insert(id);
   attempted_.emplace(id,source);
  }
  return preview_.update(clock);
 }
 std::size_t stream_count()const{return preview_.stream_count();}
 // Silences the preview; the next update starts the clips again. Call before an
 // output device change or anything else that stops the mixer's voices.
 void stop()noexcept{preview_.stop();retry_missing();}
 // Call when the project is replaced.
 void reset()noexcept{preview_.reset();attempted_.clear();failed_assets_.clear();root_.clear();}
};
}
