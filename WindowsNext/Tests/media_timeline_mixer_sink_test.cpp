#include "../Source/Core/media_timeline_audio_preview.hpp"
#include "../Source/Core/media_timeline_mixer_sink.hpp"
#include <vector>
#include <stdexcept>
int main(){
 using namespace mtb::audio;
 std::vector<float> pcm(3200,0.25f);
 bool available=true;
 AudioMixer mixer;
 MediaTimelineMixerSink sink(mixer,[&](std::uint64_t id,AudioClipView& out){
  if(!available||id!=77)return false;
  out={pcm.data(),1600,8000,2};return true;
 });
 if(!sink.start({10,77,100})||sink.active_count()!=1||mixer.active_voices()!=1)return 1;
 float output[2]{};
 if(!mixer.mix(output,1,8000,2)||output[0]!=0.25f||output[1]!=0.25f)return 2;
 if(!sink.seek(10,100)||sink.active_count()!=1||mixer.active_voices()!=1)return 3;
 output[0]=output[1]=0;
 if(!mixer.mix(output,1,8000,2)||output[0]!=0.25f||output[1]!=0.25f)return 4;
 if(sink.seek(99,0)||sink.start({11,99,0}))return 5;
 sink.stop(10);if(sink.active_count()!=0||mixer.active_voices()!=0)return 6;
 if(!sink.start({12,77,0})||!sink.start({13,77,0})||sink.active_count()!=2)return 7;
 sink.stop_all();if(sink.active_count()!=0||mixer.active_voices()!=0)return 8;
 // A transient resolver failure during a seek destroys the old mixer voice.
 using namespace mtb::sim_make;
 AssetCatalog assets;
 MediaTimeline timeline;
 if(!assets.add({77,EngineId::Fighting,AssetKind::Audio,"Music","music.wav","a",AssetState::Imported})||
    !timeline.add({10,1,77,MediaClipKind::Audio,0,10,180,{}},assets))return 9;
 MediaTimelinePlayback clock(&timeline);
 MediaTimelineAudioSync sync;
 if(!clock.play()||!sync.update(clock,sink))return 10;
 available=false;
 if(!clock.seek(50)||sync.update(clock,sink)||mixer.active_voices())return 11;
 available=true;
 clock.advance(5);
 pcm[65*8*2]=0.75f;
 if(!sync.update(clock,sink)||mixer.active_voices()!=1||sync.active_count()!=1)return 12;
 if(!mixer.mix(output,1,8000,2)||output[0]!=0.75f)return 13;
 sync.stop_all(sink);
 // Preview owns its PCM and must leave unrelated mixer voices alone.
 {
  MediaTimelineAudioPreview preview(mixer);
  DecodedWav clip;
  clip.format.sample_rate=8000;
  clip.samples=pcm;
  if(!preview.add_asset(77,std::move(clip))||!preview.update(clock))return 14;
  if(!mixer.mix(output,1,8000,2)||output[0]!=0.75f)return 15;
  DecodedWav duplicate;duplicate.samples=pcm;
  if(preview.add_asset(77,std::move(duplicate)))return 16;
  clock.pause();
  if(!preview.update(clock)||mixer.active_voices())return 17;
  if(!clock.seek(0)||!clock.play()||!preview.update(clock)||mixer.active_voices()!=1)return 18;
  if(!sink.start({99,77,0}))return 19;
  preview.reset();
  if(mixer.active_voices()!=1||preview.update(clock))return 20;
  if(!preview.add_asset(77,std::move(duplicate))||!preview.update(clock)||mixer.active_voices()!=2)return 21;
 }
 if(mixer.active_voices()!=1)return 22;
 sink.stop_all();
 // An extreme source offset must not wrap around to the first sample.
 if(sink.start({88,77,std::uint64_t{1}<<61})||mixer.active_voices())return 23;
 // 1 ms at 8 kHz ends after eight frames, even inside a larger output block.
 if(!sink.start({89,77,100,101}))return 24;
 float block[32]{};
 if(!mixer.mix(block,16,8000,2)||mixer.active_voices())return 25;
 for(unsigned i=0;i<32;++i)if(block[i]!=(i<16?0.25f:0.0f))return 26;
 sink.stop_all();
 if(!sink.start({90,77,50,180})||!mixer.mix(block,8,8000,2))return 27;
 if(sink.behind(90,111)||!sink.behind(90,112)||sink.behind(90,49))return 28;
 sink.stop_all();
 // A decoder exception must not strand a clip ID during start or seek.
 // Check the real synchronizer, mixer cursor and the first PCM sample on retry.
 bool fail=true;
 MediaTimelineMixerSink retry(mixer,[&](std::uint64_t,AudioClipView& view){
  if(fail)throw std::runtime_error("decoder failed");
  view={pcm.data(),1600,8000,2};return true;
 });
 MediaTimelinePlayback replay(&timeline);
 MediaTimelineAudioSync tracking;
 if(!replay.play())return 29;
 try{
  if(tracking.update(replay,retry)||retry.active_count()||tracking.active_count()||mixer.active_voices())return 30;
 }catch(const std::runtime_error&){return 31;}
 fail=false;
 if(!tracking.update(replay,retry)||!mixer.mix(block,1,8000,2)||block[0]!=0.25f)return 32;
 fail=true;
 if(!replay.seek(50)||tracking.update(replay,retry)||retry.active_count()||
    tracking.active_count()||mixer.active_voices())return 33;
 replay.advance(5);
 fail=false;
 if(!tracking.update(replay,retry)||tracking.active_count()!=1||retry.active_count()!=1||
    !mixer.mix(block,1,8000,2)||block[0]!=0.75f)return 34;
 tracking.stop_all(retry);
 if(mixer.active_voices())return 35;
 // A resolver can cancel playback before returning the decoded view.
 MediaTimelineMixerSink* current=nullptr;
 MediaTimelineMixerSink cancelled(mixer,[&](std::uint64_t,AudioClipView& view){
  current->stop_all();
  view={pcm.data(),1600,8000,2};return true;
 });
 current=&cancelled;
 if(cancelled.start({10,77,0})||cancelled.active_count()||mixer.active_voices())return 36;
 // A stop followed by a new start with the same ID inside the callback
 // must leave only the replacement audible, even if the first decode fails.
 bool replace=true;
 MediaTimelineMixerSink replacement(mixer,[&](std::uint64_t,AudioClipView& view){
  if(replace){
   replace=false;
   if(current->seek(10,5))return false;
   current->stop(10);
   if(!current->start({10,77,65}))return false;
   throw std::runtime_error("old request failed");
  }
  view={pcm.data(),1600,8000,2};return true;
 });
 current=&replacement;
 if(replacement.start({10,77,0})||replacement.active_count()!=1||mixer.active_voices()!=1||
    !mixer.mix(block,1,8000,2)||block[0]!=0.75f)return 37;
 replacement.stop_all();
 return mixer.active_voices()?38:0;
}
