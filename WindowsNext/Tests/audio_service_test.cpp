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
 bool write(const float* samples,std::size_t)override{++writes;last_sample=samples[0];return true;}
};
int main(){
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
 return 0;
}
