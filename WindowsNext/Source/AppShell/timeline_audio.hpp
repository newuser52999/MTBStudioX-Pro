#pragma once
#include "../Core/media_timeline.hpp"
#include "../Core/media_timeline_audio_preview.hpp"
#include "../Core/dialogue_playback_controller.hpp"
#include "../Core/project_wav_dialogue_audio_source.hpp"
#include <map>
#include <memory>
#include <utility>
#include <unordered_map>
#include <unordered_set>

namespace mtb::app {
// Kept dialogue voices for the timeline: loads each line's project WAV once and
// remembers failures, so a missing or damaged file is not read again on every
// timer tick. An entry is keyed by asset ID and content hash, so a reused ID or a
// replaced file loads afresh. forget() retries everything.
class KeptDialogueVoices final:public mtb::audio::DialogueAudioSource{
 mtb::audio::ProjectWavDialogueAudioSource files_;
 const sim_make::AssetCatalog* catalog_;
 std::map<std::pair<std::uint64_t,std::string>,std::shared_ptr<const mtb::audio::VoiceAudioBuffer>> loaded_;
 static constexpr std::size_t max_entries=256;
public:
 KeptDialogueVoices(const std::filesystem::path& root,const sim_make::AssetCatalog& catalog,sim_make::EngineId engine)
  :files_(root,catalog,engine),catalog_(&catalog){}
 bool ready()const noexcept{return files_.ready();}
 std::shared_ptr<const mtb::audio::VoiceAudioBuffer> load_voice(std::uint64_t id)override{
  const auto* record=catalog_->find(id);
  if(!record)return {};
  auto key=std::make_pair(id,record->content_hash);
  if(const auto found=loaded_.find(key);found!=loaded_.end())return found->second;
  auto audio=files_.load_voice(id);
  if(loaded_.size()>=max_entries)loaded_.clear();
  loaded_.emplace(std::move(key),audio);
  return audio;
 }
 void forget()noexcept{loaded_.clear();}
 std::size_t failed()const noexcept{std::size_t n=0;for(const auto& entry:loaded_)n+=!entry.second;return n;}
};

// Feeds the timeline audio preview with the project's clips. Use it on the thread
// that renders the mixer, and destroy it before the mixer.
class TimelineAudio {
 mtb::audio::MediaTimelineAudioPreview preview_;
 std::unordered_map<std::uint64_t,sim_make::TimelineAudioSourcePtr> attempted_;
 std::filesystem::path root_;
 std::unordered_set<std::uint64_t> failed_assets_;
 std::uint64_t seek_revision_=0;
 // Kept dialogue voices, rebuilt when the project, its folder or engine changes.
 mtb::audio::AudioMixer* mixer_;
 std::unique_ptr<KeptDialogueVoices> voices_;
 std::unique_ptr<mtb::audio::DialoguePlaybackController> dialogue_;
 const sim_make::AssetCatalog* dialogue_catalog_=nullptr;
 sim_make::EngineId dialogue_engine_=sim_make::EngineId::Fighting;
 std::filesystem::path dialogue_root_;
 bool dialogue_playing_=false;
 void drop_dialogue()noexcept{
  if(dialogue_)dialogue_->stop_all();
  dialogue_.reset();voices_.reset();dialogue_catalog_=nullptr;dialogue_root_.clear();dialogue_playing_=false;
 }
 // Retry failed streams and decodes at transport boundaries, without dropping
 // healthy streams or probing the filesystem on each timer tick.
 void retry_missing()noexcept{
  for(auto id:failed_assets_)attempted_.erase(id);
  failed_assets_.clear();
 }
public:
 explicit TimelineAudio(mtb::audio::AudioMixer& mixer):preview_(mixer),mixer_(&mixer){}
 TimelineAudio(const TimelineAudio&)=delete;
 TimelineAudio& operator=(const TimelineAudio&)=delete;
 // Plays dialogue lines that have a kept voice while the playhead is inside
 // them, on the mixer's Voice bus. `project_root` is the saved project's folder
 // (kept voices live in its Assets folder); empty when the project is unsaved.
 // Returns false when a line's kept voice could not be loaded.
 bool update_dialogue(const mtb::audio::DialogueTrack& track,const sim_make::AssetCatalog& catalog,
                      sim_make::EngineId engine,const std::filesystem::path& project_root,
                      const mtb::sim_make::MediaTimelinePlayback& clock){
  if(project_root.empty()){drop_dialogue();return true;}
  if(!dialogue_||dialogue_catalog_!=&catalog||dialogue_engine_!=engine||dialogue_root_!=project_root){
   drop_dialogue();
   voices_=std::make_unique<KeptDialogueVoices>(project_root,catalog,engine);
   if(!voices_->ready()){voices_.reset();return false;}
   dialogue_=std::make_unique<mtb::audio::DialoguePlaybackController>(*mixer_,catalog,engine,*voices_);
   dialogue_catalog_=&catalog;dialogue_engine_=engine;dialogue_root_=project_root;
  }
  if(!clock.playing()){
   // Pausing or stopping silences the lines; the next play retries failures.
   if(dialogue_playing_){dialogue_->stop_all();voices_->forget();}
   dialogue_playing_=false;
   return true;
  }
  dialogue_playing_=true;
  dialogue_->update(track,clock.position_ms());
  return voices_->failed()==0;
 }
 std::size_t dialogue_voices_playing()const noexcept{return dialogue_?dialogue_->scheduled_count():0;}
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
 void stop()noexcept{
  preview_.stop();retry_missing();
  if(dialogue_){dialogue_->stop_all();voices_->forget();}
  dialogue_playing_=false;
 }
 // Call when the project is replaced.
 void reset()noexcept{preview_.reset();attempted_.clear();failed_assets_.clear();root_.clear();drop_dialogue();}
};
}
