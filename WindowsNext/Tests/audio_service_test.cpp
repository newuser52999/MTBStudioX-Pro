#include "../Source/Core/audio_service.hpp"
#include <array>
#include <limits>
using namespace mtb::audio;
class FakeAudio final:public AudioBackend{
public:
 bool opened=false,started=false;std::size_t writes=0;float last_sample=0;
 std::vector<AudioDevice> enumerate_outputs()override{
  return {{"default","Default output",true,true,{}},{"input","Microphone",false,false,{}},{"", "Invalid",false,true,{}}};
 }
 bool open(const std::string&,const AudioFormat&)override{opened=true;return true;}
 bool start()override{started=true;return true;}
 void stop()noexcept override{started=false;}
 void close()noexcept override{opened=false;}
 std::size_t space=0;
 bool query_ok=true;
 std::vector<std::size_t> blocks;
 std::vector<float> captured;
 unsigned channels=2;
 bool writable_frames(std::size_t& frames)override{frames=space;return query_ok;}
 bool write(const float* samples,std::size_t frames)override{
  blocks.push_back(frames);
  captured.insert(captured.end(),samples,samples+frames*channels);
  ++writes;last_sample=samples[0];return true;}
};
int main(){
 // Simulate seven hours with a 100 ppm fast endpoint, a changing queue
 // and nonintegral frames per UI tick. Absolute conversion must never drift.
 for(unsigned rate:{44100u,48000u,96000u,192000u}){
  OutputFrameClock clock;
  std::uint64_t prior=0,total=0;
  for(std::uint64_t tick=1;tick<=2520000;++tick){
   const auto consumed=tick*rate*10001/1000000;
   const auto pending=rate/50+tick%97;
   clock.submitted=consumed+pending;
   std::uint64_t position=0;
   if(!clock.position_ms(pending,rate,position)||position<prior)return 30;
   total+=position-prior;
   if(total!=consumed*1000/rate)return 31;
   prior=position;
  }
  if(total!=25202520)return 32;
  clock={};
  if(clock.position_ms(1,rate,total)||clock.position_ms(0,0,total)||
     !clock.position_ms(0,rate,total)||total)return 33;
 }
 FakeAudio backend;AudioService audio(&backend);
 if(!audio.available()||audio.devices().size()!=1)return 1;
 AudioFormat format;
 if(!audio.configure("default",format)||!audio.start()||audio.status()!=AudioStatus::Running)return 2;
 std::array<float,1024> pcm{};
 if(!audio.submit(pcm.data(),512)||backend.writes!=1)return 3;
 pcm[0]=std::numeric_limits<float>::quiet_NaN();if(audio.submit(pcm.data(),512))return 4;
 if(audio.set_master_gain(-0.1f)||audio.set_master_gain(1.1f)||!audio.set_master_gain(0.7f))return 5;
 pcm[0]=1.0f;if(!audio.submit(pcm.data(),512)||backend.last_sample<0.69f||backend.last_sample>0.71f)return 11;
 if(audio.configure("missing",format))return 6;
 audio.stop();if(backend.opened||backend.started||audio.status()!=AudioStatus::Stopped)return 7;
 if(!audio.start())return 8;
 audio.stop();if(backend.opened||backend.started)return 12;
 AudioFormat bad;bad.sample_rate=1000;if(audio.configure("default",bad))return 9;
 AudioService absent;if(absent.available()||!absent.devices().empty()||absent.start())return 10;
 AudioMixer mixer;
 std::array<float,300> ramp{};
 for(unsigned i=0;i<ramp.size();++i)ramp[i]=i/512.0f;
 for(unsigned channels:{1u,2u,4u,6u,8u}){
  format.channels=backend.channels=channels;
  format.frames_per_buffer=64;
  backend.blocks.clear();backend.captured.clear();
  if(!audio.set_master_gain(0.5f)||!audio.configure("default",format)||!audio.start())return 13;
  if(!mixer.play({ramp.data(),150,48000,2}).valid())return 14;
  backend.space=0;
  if(!audio.render_available(mixer)||!backend.blocks.empty())return 15;
  backend.space=13;
  backend.query_ok=false;
  if(audio.render_available(mixer)||!backend.blocks.empty())return 16;
  backend.query_ok=true;
  if(!audio.render_available(mixer))return 17;
  backend.space=137;
  if(!audio.render_available(mixer)||mixer.active_voices()!=0)return 18;
  if(backend.blocks!=std::vector<std::size_t>{13,64,64,9})return 19;
  for(unsigned i=0;i<150;++i){
   const auto* frame=backend.captured.data()+channels*i;
   if(channels==1){
    if(frame[0]!=(ramp[2*i]+ramp[2*i+1])*0.25f)return 20;
   }else{
    if(frame[0]!=ramp[2*i]*0.5f||frame[1]!=ramp[2*i+1]*0.5f)return 21;
    for(unsigned c=2;c<channels;++c)if(frame[c]!=0)return 22;
   }
  }
  backend.blocks.clear();
  backend.space=99999;
  if(!audio.render_available(mixer)||backend.blocks.size()!=4)return 23;
  audio.stop();
 }
 return 0;
}
