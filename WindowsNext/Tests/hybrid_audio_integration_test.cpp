#include "../Source/Core/hybrid_engine.hpp"
#include <cstdint>
#include <filesystem>
#include <vector>
#include <cstdio>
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
 std::error_code ec;
 const auto root=std::filesystem::temp_directory_path()/"mtbstudiox_audio_project_persistence";
 const auto source_root=root/"source";
 const auto saved_root=root/"saved";
 std::filesystem::remove_all(root,ec);
 FakeOutput output;HybridEngine author;author.set_audio_backend(&output);
 mtb::sim_make::ProjectSetup project;project.project_name="Persistent audio integration";project.engine=mtb::sim_make::EngineId::Fighting;
 if(!author.create_project(project)){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",1);return 1;}
 if(!author.import_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike,wav(),
    source_root,".assets/audio/1.wav","Test strike",1,0.8f)){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",2);return 2;}
 if(author.import_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike,wav(),
    source_root,".assets/audio/unsupported.mp3","Unsupported extension",2,0.8f)){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",13);return 13;}
 if(std::filesystem::exists(source_root/".assets/audio/unsupported.mp3")){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",14);return 14;}
 if(!std::filesystem::exists(source_root/".assets/audio/1.wav")){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",3);return 3;}
 const auto project_file=saved_root/"Persistent Audio.mtbx";
 if(!author.save_project_file(project_file,2)){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",4);return 4;}
 if(!std::filesystem::exists(saved_root/".assets/audio/1.wav")){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",5);return 5;}
 HybridEngine restored;FakeOutput restored_output;restored.set_audio_backend(&restored_output);
 if(!restored.load_project_file(project_file)){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",6);return 6;}
 const auto* binding=restored.project().audio_bindings().find(
   static_cast<std::uint8_t>(SpecialistAudioEngine::Fighting),
   static_cast<std::uint8_t>(SoundEvent::FightingStrike));
 if(!binding||binding->asset_id!=1||binding->gain<0.799f||binding->gain>0.801f){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",7);return 7;}
 AudioFormat format;format.frames_per_buffer=64;
 if(!restored.configure_audio_output("out",format)||!restored.start_audio()){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",8);return 8;}
 if(!restored.play_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike).valid()){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",9);return 9;}
 if(!restored.render_audio_block()||restored_output.writes!=1||restored_output.first<0.79f){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",10);return 10;}
 if(restored.audio_mixer().active_voices()!=0){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",11);return 11;}
 if(!restored.shutdown()||restored_output.opened||restored_output.started){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",12);return 12;}
 const auto saved_audio=saved_root/".assets/audio/1.wav";
 {std::fstream tamper(saved_audio,std::ios::binary|std::ios::in|std::ios::out);if(!tamper){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",15);return 15;}tamper.seekp(44);char byte=0;tamper.write(&byte,1);tamper.flush();if(!tamper){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",16);return 16;}}
 HybridEngine integrity_check;
 if(integrity_check.load_project_file(project_file)){std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",17);return 17;}
 std::filesystem::remove_all(root,ec);
 {std::fprintf(stderr,"hybrid_audio_integration_test failed at check %d\\n",0);return 0;}
}
