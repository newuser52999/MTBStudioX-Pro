// Importing a WAV for a sound event never writes over a file that is already
// there. Two projects saved in one folder share its .assets folder, and the
// import used to truncate whatever had the chosen name, then delete it when
// the binding failed. A path that differs only in letter case or slash from
// one the project already lists names the same file on Windows.
#include "../Source/Core/hybrid_engine.hpp"
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using namespace mtb::audio;
using namespace mtb::hybrid;
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(s[i]));}
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(v&255);b.push_back((v>>8)&255);}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back((v>>(8*i))&255);}
static std::vector<std::uint8_t> wav(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");u32(b,52);tag(b,"WAVE");tag(b,"fmt ");u32(b,16);
 u16(b,1);u16(b,2);u32(b,48000);u32(b,192000);u16(b,4);u16(b,16);
 tag(b,"data");u32(b,16);for(int i=0;i<8;++i)u16(b,32767);return b;
}
static std::string read_all(const std::filesystem::path& p){
 std::ifstream in(p,std::ios::binary);
 return std::string(std::istreambuf_iterator<char>(in),{});
}
static int fail(int check){
 std::fprintf(stderr,"sound_event_import_overwrite_test failed at check %d\n",check);
 return check;
}
int main(){
 std::error_code ec;
 const auto root=std::filesystem::temp_directory_path()/"mtbstudiox_sound_event_import_overwrite";
 std::filesystem::remove_all(root,ec);
 std::filesystem::create_directories(root/".assets/audio",ec);
 if(ec)return fail(1);
 // Another project in this folder already owns 1.wav.
 const std::string other="another project's sound";
 {std::ofstream out(root/".assets/audio/1.wav",std::ios::binary);out<<other;}

 HybridEngine engine;
 mtb::sim_make::ProjectSetup setup;setup.project_name="Overwrite";setup.engine=mtb::sim_make::EngineId::Fighting;
 if(!engine.create_project(setup))return fail(2);
 if(engine.import_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike,wav(),
    root,".assets/audio/1.wav","Strike",1))return fail(3);
 if(read_all(root/".assets/audio/1.wav")!=other)return fail(4);
 if(engine.project().assets().find(1)||engine.project().audio_bindings().find(0,0))return fail(5);

 // A free name works, and the other project's file is untouched.
 if(!engine.import_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike,wav(),
    root,".assets/audio/2.wav","Strike",2))return fail(6);
 const auto bytes=wav();
 if(read_all(root/".assets/audio/2.wav")!=std::string(bytes.begin(),bytes.end()))return fail(7);
 if(read_all(root/".assets/audio/1.wav")!=other)return fail(8);

 // The same file as asset 2 under another case or slash is refused, before
 // anything is written.
 for(const char* alias:{".assets/AUDIO/2.WAV",".assets\\audio\\2.wav",".Assets/Audio/2.wav"}){
  if(engine.import_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingBlock,wav(),
     root,alias,"Alias",3))return fail(9);
  if(engine.project().assets().find(3))return fail(10);
 }
 if(engine.project().audio_bindings().find(0,static_cast<std::uint8_t>(SoundEvent::FightingBlock)))return fail(12);

 // A failed binding (event of another engine) removes only the file it wrote.
 if(engine.import_sound_event(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerJump,wav(),
    root,".assets/audio/4.wav","Jump",4))return fail(13);
 if(std::filesystem::exists(root/".assets/audio/4.wav"))return fail(14);
 if(read_all(root/".assets/audio/1.wav")!=other||!std::filesystem::exists(root/".assets/audio/2.wav"))return fail(15);

 // A distinct name in the same folder still imports.
 if(!engine.import_sound_event(SpecialistAudioEngine::Fighting,SoundEvent::FightingBlock,wav(),
    root,".assets/audio/2_2.wav","Block",5))return fail(16);
 if(engine.project().assets().records().size()!=2)return fail(17);

 std::filesystem::remove_all(root,ec);
 std::puts("sound_event_import_overwrite_test passed");
 return 0;
}
