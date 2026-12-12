#include "../Source/Core/hybrid_engine.hpp"
#include <cstdint>
#include <vector>
using namespace mtb::audio;
using namespace mtb::hybrid;
class FakeOutput final:public AudioBackend{
public:
 unsigned writes=0;float first=0;bool opened=false,started=false;
 std::vector<AudioDevice> enumerate_outputs()override{return {{"out","Test output",true,true,{}}};}
 bool open(const std::string&,const AudioFormat&)override{opened=true;return true;}
 bool start()override{started=true;return true;}
 void stop()noexcept override{started=false;}
 void close()noexcept override{opened=false;}
 bool write(const float* pcm,std::size_t)override{++writes;first=pcm[0];return true;}
};
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(s[i]));}
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(v&255);b.push_back((v>>8)&255);}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back((v>>(8*i))&255);}
static std::vector<std::uint8_t> wav(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");u32(b,52);tag(b,"WAVE");tag(b,"fmt ");u32(b,16);
 u16(b,1);u16(b,2);u32(b,48000);u32(b,192000);u16(b,4);u16(b,16);
 tag(b,"data");u32(b,16);for(int i=0;i<8;++i)u16(b,32767);return b;
}
int main(){
 FakeOutput output;HybridEngine engine;engine.set_audio_backend(&output);
 mtb::sim_make::ProjectSetup project;project.project_name="Audio integration";project.engine=mtb::sim_make::EngineId::Fighting;
 if(!engine.create_project(project))return 1;
 AudioFormat format;format.frames_per_buffer=64;
 if(!engine.configure_audio_output("out",format)||!engine.start_audio())return 2;
 if(!engine.load_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike,wav()))return 3;
 if(!engine.play_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike).valid())return 4;
 if(!engine.render_audio_block()||output.writes!=1||output.first<0.99f)return 5;
 if(engine.audio_mixer().active_voices()!=0)return 6;
 if(!engine.shutdown()||output.opened||output.started)return 7;
 return 0;
}
