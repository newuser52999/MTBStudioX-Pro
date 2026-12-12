#include "../Source/Core/audio_mixer.hpp"
#include "../Source/Core/wav_stream_decoder.hpp"
#include "../Source/Core/audio_stream_player.hpp"
#include <thread>
#include <chrono>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>
using namespace mtb::audio;
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(s[i]));}
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(v&255);b.push_back((v>>8)&255);}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back((v>>(8*i))&255);}
static std::vector<std::uint8_t> wav(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");u32(b,52);tag(b,"WAVE");tag(b,"fmt ");u32(b,16);
 u16(b,1);u16(b,2);u32(b,48000);u32(b,192000);u16(b,4);u16(b,16);
 tag(b,"data");u32(b,16);
 for(int i=0;i<4;++i){u16(b,static_cast<unsigned>(static_cast<std::int16_t>((i+1)*8192)));u16(b,static_cast<unsigned>(static_cast<std::int16_t>(-(i+1)*8192)));}
 return b;
}
int main(){
 const auto path=std::filesystem::temp_directory_path()/"mtbstudiox_stream_test.wav";
 const auto bytes=wav();{std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));if(!out)return 1;}
 AudioStreamBuffer ring(2,2);WavStreamDecoder decoder(2);
 if(!decoder.open(path.string())||decoder.sample_rate()!=48000||decoder.channels()!=2)return 2;
 if(decoder.pump(ring)!=2||ring.available_frames()!=2||decoder.finished())return 3;
 if(decoder.pump(ring)!=0)return 4;
 AudioMixer mixer;auto voice=mixer.play_stream(ring,decoder.sample_rate());
 if(!voice.valid())return 5;
 std::array<float,4> output{};
 if(!mixer.mix(output.data(),2,48000,2)||output[0]<0.24f||output[0]>0.26f||output[1]>-0.24f)return 6;
 if(decoder.pump(ring)!=2||!decoder.finished()||!ring.finished())return 7;
 if(!mixer.mix(output.data(),2,48000,2)||mixer.active_voices()!=0)return 8;
 if(output[0]<0.74f||output[0]>0.76f||output[1]>-0.74f)return 9;
 decoder.close();
 AudioStreamPlayer mismatched(2,2,1);
 if(mismatched.start(path.string()))return 16;
 AudioStreamPlayer player(2,2,2);
 if(!player.start(path.string())||player.sample_rate()!=48000)return 10;
 for(int i=0;i<500&&player.buffer().available_frames()<2;++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(player.buffer().available_frames()!=2)return 11;
 auto streamed=mixer.play_stream(player.buffer(),player.sample_rate());
 if(!streamed.valid())return 12;
 if(!mixer.mix(output.data(),2,48000,2))return 13;
 for(int i=0;i<500&&player.buffer().available_frames()<2&&!player.buffer().finished();++i)
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(player.buffer().available_frames()!=2||!player.buffer().finished())return 14;
 if(!mixer.mix(output.data(),2,48000,2)||mixer.active_voices()!=0)return 15;
 player.stop();
 std::error_code ec;std::filesystem::remove(path,ec);
 return 0;
}
