#include "../Source/AppShell/timeline_audio.hpp"
#include <cassert>
#include <cmath>
#include <vector>
#include "../Source/Core/project_wav.hpp"
#include <chrono>
#include <fstream>

static void stream_recording(){
 using namespace mtb;
 using namespace mtb::sim_make;
 namespace fs=std::filesystem;
 const auto root=fs::temp_directory_path()/("mtb-timeline-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 assert(fs::create_directory(root));
 const auto file=root/"long recording.WAV";
 constexpr unsigned ms=3600000,rate=48000,bytes=ms/1000*rate*2;
 {
  // One hour of mono PCM. Sparse seeks let us test a late clip without
  // allocating an hour of samples in either the test or the loader.
  std::ofstream out(file,std::ios::binary);
  auto le=[&](unsigned v,int n=4){for(int i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
  out<<"RIFF";le(36+bytes);out<<"WAVEfmt ";le(16);le(1,2);le(1,2);
  le(rate);le(rate*2);le(2,2);le(16,2);out<<"data";le(bytes);
  le(8192,2);
  out.seekp(44+bytes-96000);le(16384,2);
  out.seekp(44+bytes-192);for(int i=0;i<96;++i)le(4096,2);
  out.close();assert(out);
 }
 audio::WavStreamDecoder decoder;
 assert(decoder.open(file)&&decoder.duration_ms()==ms&&!decoder.select_ms(ms));
 assert(!decoder.select_ms(UINT64_MAX)&&!decoder.select_ms(10,10));
 decoder.close();
 AssetCatalog assets;
 AssetRecord record{1,EngineId::Platformer,AssetKind::Audio,"Recording","long recording.WAV","",AssetState::Imported};
 assert(assets.add(record)&&audio::project_size_ok(record,file,fs::file_size(file)));
 record.content_hash="fnv1a64:123456789";
 assert(audio::matches_project_hash(record,"fnv1a64:00000000075bcd15"));
 assert(!audio::matches_project_hash(record,"fnv1a64:00000000075bcd16"));
 record.kind=AssetKind::Background;
 assert(!audio::matches_project_hash(record,"fnv1a64:00000000075bcd15"));
 assert(!audio::project_size_ok(record,file,fs::file_size(file)));
 MediaTimeline timeline;
 timeline.bind_audio_root(root);
 assert(timeline.add({1,1,1,MediaClipKind::Audio,0,0,ms,{}},assets));
 MediaTimelinePlayback clock(&timeline);
 audio::AudioMixer mixer;
 app::TimelineAudio preview(mixer);
 auto update=[&](){return preview.update(timeline,clock,[](auto,auto&){assert(false);return false;});};
 auto sample=[&](){float out=0;assert(mixer.mix(&out,1,rate,1));return out;};
 assert(clock.play()&&update()&&preview.stream_count()==1&&sample()==0.25f);
 assert(clock.seek(ms-1000)&&update()&&sample()==0.5f);
 clock.pause();assert(update()&&!preview.stream_count()&&sample()==0);
 assert(clock.play()&&update()&&sample()==0.5f);
 preview.stop();assert(!mixer.active_voices()&&update()&&sample()==0.5f);
 // Independent cursors for overlapping references to the same recording.
 assert(timeline.add({2,2,1,MediaClipKind::Audio,0,ms-1000,1000,{}},assets));
 assert(clock.seek(0)&&update()&&preview.stream_count()==2&&sample()==0.75f);
 assert(timeline.remove(2)&&timeline.trim(1,0,ms-2,1,assets));
 assert(update()&&preview.stream_count()==1);
 float end[64]{};
 assert(mixer.mix(end,64,rate,1));
 for(unsigned i=0;i<64;++i)assert(end[i]==(i<48?0.125f:0.0f));
 assert(mixer.active_voices()==0);
 clock.stop();assert(update()&&!preview.stream_count());
 AssetCatalog replacement;
 record.kind=AssetKind::Audio;
 record.relative_source="renamed.WaV";
 assert(replacement.add(record));
 timeline.clear();
 assert(timeline.add({1,1,1,MediaClipKind::Audio,0,0,ms,{}},replacement));
 // The original file still exists. Reusing the ID must not play stale audio.
 assert(clock.play()&&!update()&&!mixer.active_voices());
 // Restoring the file and seeking must work without a project reset.
 fs::rename(file,root/record.relative_source);
 assert(!update()); // avoid polling the disk on every playback tick
 assert(clock.seek(0)&&update()&&sample()==0.25f);
 clock.stop();preview.reset();
 fs::rename(root/record.relative_source,file);
 assert(clock.play()&&!update());
 clock.pause();assert(update());
 fs::rename(file,root/record.relative_source);
 assert(clock.play()&&update()&&sample()==0.25f);
 clock.stop();preview.reset();
 assert(fs::remove(root/record.relative_source));
 assert(clock.play()&&!update()&&!mixer.active_voices());
 clock.stop();preview.reset();
 // At 192 kHz a 2048-frame output callback needs 8192 source frames
 // immediately, even if the background worker has not been scheduled yet.
 constexpr unsigned fast_rate=192000,fast_bytes=fast_rate*2;
 {
  std::ofstream out(root/record.relative_source,std::ios::binary);
  auto le=[&](unsigned v,int n=4){for(int i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
  out<<"RIFF";le(36+fast_bytes);out<<"WAVEfmt ";le(16);le(1,2);le(2,2);
  le(fast_rate);le(fast_bytes);le(2,2);le(8,2);out<<"data";le(fast_bytes);
  for(unsigned i=0;i<fast_rate;++i){out.put(static_cast<char>(192+i%32));out.put(64);}
  out.close();assert(out);
 }
 timeline.clear();
 assert(timeline.add({1,1,1,MediaClipKind::Audio,0,0,1000,{}},replacement));
 assert(clock.play());
 for(unsigned ms_offset:{0u,431u,900u,13u}){
  assert(clock.seek(ms_offset)&&update());
  float block[4096]{};
  assert(mixer.mix(block,2048,48000,2));
  for(unsigned i=0;i<2048;++i){
   assert(block[2*i]==(64+(4*i)%32)/128.0f);
   assert(block[2*i+1]==-0.5f);
  }
 }
 preview.reset();assert(fs::remove(root/record.relative_source));
 assert(fs::remove(root));
}

static void reimport_decoded_audio(){
 using namespace mtb;
 using namespace mtb::sim_make;
 MediaTimeline timeline;
 timeline.bind_audio_root("project");
 MediaTimelinePlayback clock(&timeline);
 audio::AudioMixer mixer;
 app::TimelineAudio preview(mixer);
 unsigned loads=0;
 float tone=0.25f;
 auto update=[&](){
  return preview.update(timeline,clock,[&](std::uint64_t id,audio::DecodedWav& clip){
   assert(id==1);
   ++loads;
   clip.format.sample_rate=48000;clip.format.channels=1;
   clip.samples.assign(48000,tone);
   return true;
  });
 };
 auto sample=[&](){float out=0;assert(mixer.mix(&out,1,48000,1));return out;};
 auto replace=[&](const char* name,const char* hash){
  preview.stop();
  timeline.clear();
  AssetCatalog assets;
  assert(assets.add({1,EngineId::Platformer,AssetKind::Audio,"Tone",name,hash,AssetState::Imported}));
  assert(timeline.add({1,1,1,MediaClipKind::Audio,0,0,1000,{}},assets));
 };
 replace("a.mp3","first");
 assert(clock.play()&&update()&&sample()==tone&&loads==1);
 // Reusing both IDs must not resurrect decoded samples from the previous file.
 tone=-0.5f;
 replace("b.mp3","first");
 assert(update()&&sample()==tone&&loads==2);
 tone=0.125f;
 replace("b.mp3","second");
 assert(update()&&sample()==tone&&loads==3);
 assert(update()&&sample()==tone&&loads==3);
 // Legacy imports may have no hash and can reuse the exact same filename.
 replace("legacy.mp3","");
 assert(update()&&sample()==tone&&loads==4);
 tone=-0.25f;
 replace("legacy.mp3","");
 assert(update()&&sample()==tone&&loads==5);
 // Extra references to a live source keep its cached samples.
 AssetCatalog same;
 assert(same.add({1,EngineId::Platformer,AssetKind::Audio,"Tone","legacy.mp3","",AssetState::Imported}));
 assert(timeline.add({2,1,1,MediaClipKind::Audio,1000,0,1000,{}},same));
 assert(timeline.remove(1)&&clock.seek(1000));
 assert(update()&&sample()==tone&&loads==5);
 assert(timeline.remove(2)&&!timeline.audio_source(1));
}

// Kept dialogue voices: a line with a saved project WAV sounds on the Voice bus
// only while the playhead is inside it; a missing file is reported, read once,
// and retried after a pause; an unsaved project plays none.
static void kept_dialogue_voices(){
 using namespace mtb;
 using namespace mtb::sim_make;
 namespace fs=std::filesystem;
 const auto root=fs::temp_directory_path()/("mtb-dialogue-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 assert(fs::create_directories(root/"Assets"));
 {
  constexpr unsigned rate=48000,frames=24000,bytes=frames*2;
  std::ofstream out(root/"Assets"/"voice_line_1_5.wav",std::ios::binary);
  auto le=[&](unsigned v,int n=4){for(int i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
  out<<"RIFF";le(36+bytes);out<<"WAVEfmt ";le(16);le(1,2);le(1,2);
  le(rate);le(rate*2);le(2,2);le(16,2);out<<"data";le(bytes);
  for(unsigned i=0;i<frames;++i)le(16384,2);
  out.close();assert(out);
 }
 AssetCatalog assets;
 assert(assets.add({5,EngineId::Platformer,AssetKind::Audio,"Voice line 1","Assets/voice_line_1_5.wav","",AssetState::Imported}));
 assert(assets.add({6,EngineId::Platformer,AssetKind::Audio,"Voice line 2","Assets/missing.wav","",AssetState::Imported}));
 assert(assets.add({7,EngineId::Platformer,AssetKind::Audio,"Bed","Assets/bed.wav","",AssetState::Imported}));
 MediaTimeline timeline;
 // A silent clip only gives the clock a length; its file does not exist.
 assert(timeline.add({1,1,7,MediaClipKind::Audio,0,0,5000,""},assets));
 MediaTimelinePlayback clock(&timeline);
 audio::DialogueTrack track;
 assert(track.add({1,1000,2000,"Hello","en",5}));
 assert(track.add({2,3000,4000,"Missing","en",6}));
 assert(track.add({3,4200,4800,"No voice","en",0}));
 audio::AudioMixer mixer;
 app::TimelineAudio player(mixer);
 auto update=[&](const fs::path& folder){return player.update_dialogue(track,assets,EngineId::Platformer,folder,clock);};
 // Stopped: nothing plays.
 assert(clock.seek(1500)&&update(root)&&player.dialogue_voices_playing()==0&&!mixer.active_voices());
 // Playing inside line 1: its kept voice sounds.
 assert(clock.play()&&update(root)&&player.dialogue_voices_playing()==1&&mixer.active_voices()==1);
 std::vector<float> out(64*2,0.0f);
 assert(mixer.mix(out.data(),64,48000,2)&&out[0]>0.1f);
 // Leaving the line stops it.
 assert(clock.seek(2500)&&update(root)&&player.dialogue_voices_playing()==0&&!mixer.active_voices());
 // Line 2's file is missing: reported, nothing plays.
 assert(clock.seek(3500)&&!update(root)&&player.dialogue_voices_playing()==0);
 assert(!update(root));
 // A line without a kept voice is silent and not an error; the old failure stays
 // remembered until a pause.
 assert(clock.seek(4500)&&!update(root)&&player.dialogue_voices_playing()==0);
 clock.pause();
 assert(update(root));
 // Seeking back into line 1 plays it again.
 assert(clock.play()&&clock.seek(1200)&&update(root)&&player.dialogue_voices_playing()==1);
 // Pause silences it.
 clock.pause();
 assert(update(root)&&player.dialogue_voices_playing()==0&&!mixer.active_voices());
 // stop() silences a playing line too.
 assert(clock.play()&&update(root)&&player.dialogue_voices_playing()==1);
 player.stop();
 assert(!mixer.active_voices()&&player.dialogue_voices_playing()==0);
 // An unsaved project (no folder) plays no kept voices.
 assert(update(fs::path{})&&player.dialogue_voices_playing()==0&&!mixer.active_voices());
 // A voice for another engine's project is refused.
 assert(player.update_dialogue(track,assets,EngineId::Fighting,root,clock)&&player.dialogue_voices_playing()==0);
 // reset() drops everything.
 assert(update(root)&&player.dialogue_voices_playing()==1);
 player.reset();
 assert(!mixer.active_voices()&&player.dialogue_voices_playing()==0);
 std::error_code ignored;fs::remove_all(root,ignored);
}

int main(){
 kept_dialogue_voices();
 reimport_decoded_audio();
 stream_recording();
 using namespace mtb::sim_make;
 AssetCatalog assets;
 for(std::uint64_t id:{1,2}){
  assert(assets.add({id,EngineId::Platformer,AssetKind::Audio,"Tone "+std::to_string(id),"Assets/tone_"+std::to_string(id)+".wav","",AssetState::Imported}));
 }
 MediaTimeline timeline;
 assert(timeline.add({1,1,1,MediaClipKind::Audio,0,0,1000,""},assets));
 assert(timeline.add({2,2,1,MediaClipKind::Audio,2000,0,500,""},assets));
 MediaTimelinePlayback clock(&timeline);

 mtb::audio::AudioMixer mixer;
 unsigned loads=0;
 bool fail=false,empty=false;
 auto load=[&](std::uint64_t id,mtb::audio::DecodedWav& clip){
  ++loads;
  if(fail)return false;
  if(empty)return true;
  assert(id==1);
  clip.format.sample_rate=48000;clip.format.channels=1;
  clip.samples.assign(48000*2,0.5f);
  return true;
 };
 auto audible=[&]{
  std::vector<float> out(512*2,0.0f);
  assert(mixer.mix(out.data(),512,48000,2));
  for(float sample:out)if(std::fabs(sample)>0.01f)return true;
  return false;
 };
 {
  mtb::app::TimelineAudio audio(mixer);
  // Nothing is decoded or played while stopped.
  assert(audio.update(timeline,clock,load)&&loads==0&&!audible());
  assert(clock.play());
  assert(audio.update(timeline,clock,load)&&loads==1&&audible());
  clock.pause();
  assert(audio.update(timeline,clock,load)&&!audible());
  assert(clock.play()&&audio.update(timeline,clock,load)&&audible()&&loads==1);
  // A gap between clips is silent; seeking back into a clip is audible again.
  assert(clock.seek(1500)&&audio.update(timeline,clock,load)&&!audible());
  assert(clock.seek(2100)&&audio.update(timeline,clock,load)&&audible());
  // stop() silences until the next update, as around an output device change.
  audio.stop();assert(!audible());
  assert(audio.update(timeline,clock,load)&&audible()&&loads==1);
  // A replaced project decodes its own assets; a failure is cached until a transport change.
  audio.reset();assert(!audible());
  fail=true;
  assert(!audio.update(timeline,clock,load)&&loads==2);
  assert(!audio.update(timeline,clock,load)&&loads==2&&!audible());
  fail=false;
  assert(clock.seek(2150)&&audio.update(timeline,clock,load)&&loads==3&&audible());
  // A decoder that returns no usable samples must also be retried on resume.
  audio.reset();
  empty=true;
  assert(!audio.update(timeline,clock,load)&&loads==4&&!audible());
  assert(!audio.update(timeline,clock,load)&&loads==4);
  clock.pause();
  assert(audio.update(timeline,clock,load)&&loads==4);
  empty=false;
  assert(clock.play()&&audio.update(timeline,clock,load)&&loads==5&&audible());
 }
 assert(!audible()); // destroying the preview releases its voices
}
