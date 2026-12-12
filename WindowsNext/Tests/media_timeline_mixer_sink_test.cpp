#include "../Source/Core/media_timeline_mixer_sink.hpp"
#include <vector>
int main(){
 using namespace mtb::audio;
 std::vector<float> pcm(3200,0.25f);
 AudioMixer mixer;
 MediaTimelineMixerSink sink(mixer,[&](std::uint64_t id,AudioClipView& out){
  if(id!=77)return false;
  out={pcm.data(),1600,8000,2};return true;
 });
 if(!sink.start({10,77,100})||sink.active_count()!=1||mixer.active_voices()!=1)return 1;
 float output[2]{};
 if(!mixer.mix(output,1,8000,2)||output[0]!=0.25f||output[1]!=0.25f)return 2;
 if(!sink.seek(10,200)||sink.active_count()!=1||mixer.active_voices()!=1)return 3;
 output[0]=output[1]=0;
 if(!mixer.mix(output,1,8000,2)||output[0]!=0.25f||output[1]!=0.25f)return 4;
 if(sink.seek(99,0)||sink.start({11,99,0}))return 5;
 sink.stop(10);if(sink.active_count()!=0||mixer.active_voices()!=0)return 6;
 if(!sink.start({12,77,0})||!sink.start({13,77,0})||sink.active_count()!=2)return 7;
 sink.stop_all();if(sink.active_count()!=0||mixer.active_voices()!=0)return 8;
 return 0;
}
