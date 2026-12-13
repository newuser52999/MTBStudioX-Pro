#include "../Source/AppShell/timeline_audio.hpp"
#include <cassert>
#include <cmath>
#include <vector>
int main(){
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
 bool fail=false;
 auto load=[&](std::uint64_t id,mtb::audio::DecodedWav& clip){
  ++loads;
  if(fail)return false;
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
  // A replaced project decodes its own assets; a failed load is reported, not retried.
  audio.reset();assert(!audible());
  fail=true;
  assert(!audio.update(timeline,clock,load)&&loads==2);
  assert(!audio.update(timeline,clock,load)&&loads==2&&!audible());
  fail=false;audio.reset();
  assert(audio.update(timeline,clock,load)&&loads==3&&audible());
 }
 assert(!audible()); // destroying the preview releases its voices
}
