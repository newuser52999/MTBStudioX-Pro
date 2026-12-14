#include "../Source/Core/audio_mixer.hpp"
#include "../Source/Core/wav_stream_decoder.hpp"
#include "../Source/Core/audio_stream_player.hpp"
#include <thread>
#include <cstdio>
#include <chrono>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>
using namespace mtb::audio;
static int fail(int code){std::fprintf(stderr,"wav_stream_decoder_test failure: %d\\n",code);return code;}
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(s[i]));}
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(v&255);b.push_back((v>>8)&255);}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back((v>>(8*i))&255);}
static std::vector<std::uint8_t> wav(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");u32(b,52);tag(b,"WAVE");tag(b,"fmt ");u32(b,16);
 u16(b,1);u16(b,2);u32(b,48000);u32(b,192000);u16(b,4);u16(b,16);
 tag(b,"data");u32(b,16);
 for(int sample : {8192,16384,24576,-32768}){
  u16(b,static_cast<unsigned>(sample));
  u16(b,static_cast<unsigned>(sample==-32768?sample:-sample));
 }
 return b;
}
int main(){
 const auto path=std::filesystem::temp_directory_path()/"mtbstudiox_stream_test.wav";
 const auto bytes=wav();{std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));if(!out)return fail(1);}
 AudioStreamBuffer ring(2,2);WavStreamDecoder decoder(2);
 if(!decoder.open(path.string())||decoder.sample_rate()!=48000||decoder.channels()!=2)return fail(2);
 if(decoder.pump(ring)!=2||ring.available_frames()!=2||decoder.finished())return fail(3);
 if(decoder.pump(ring)!=0)return fail(4);
 AudioMixer mixer;auto voice=mixer.play_stream(ring,decoder.sample_rate());
 if(!voice.valid())return fail(5);
 std::array<float,4> output{};
 if(!mixer.mix(output.data(),2,48000,2)||
    output!=std::array<float,4>{{0.25f,-0.25f,0.5f,-0.5f}})return fail(6);
 if(decoder.pump(ring)!=2||!decoder.finished()||!ring.finished())return fail(7);
 if(!mixer.mix(output.data(),2,48000,2)||mixer.active_voices()!=0)return fail(8);
 if(output!=std::array<float,4>{{0.75f,-0.75f,-1.0f,-1.0f}})return fail(9);
 decoder.close();
 AudioStreamPlayer mismatched(2,2,1);
 if(mismatched.start(path.string()))return fail(16);
 AudioStreamPlayer player(2,2,2);
 if(!player.start(path.string())||player.sample_rate()!=48000)return fail(10);
 for(int i=0;i<500&&player.buffer().available_frames()<2;++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(player.buffer().available_frames()!=2)return fail(11);
 auto streamed=mixer.play_stream(player.buffer(),player.sample_rate());
 if(!streamed.valid())return fail(12);
 if(!mixer.mix(output.data(),2,48000,2))return fail(13);
 for(int i=0;i<500&&!player.buffer().finished();++i)
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(player.buffer().available_frames()!=2||!player.buffer().finished())return fail(14);
 if(!mixer.mix(output.data(),2,48000,2)||mixer.active_voices()!=0)return fail(15);
 player.stop();
 if(!player.start(path)||player.buffer().finished())return fail(24);
 player.stop();
 if(!player.buffer().finished()||player.running())return fail(25);
 auto write_fixture=[&](const std::vector<std::uint8_t>& data){
  std::ofstream out(path,std::ios::binary);
  out.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()));
  out.close();
  return out.good();
 };
 auto invalid=bytes;
 invalid.pop_back();
 if(!write_fixture(invalid)||decoder.open(path.string()))return fail(17);
 invalid=bytes;
 invalid.insert(invalid.end(),bytes.begin()+36,bytes.end());
 invalid[4]=76;
 if(!write_fixture(invalid)||decoder.open(path.string()))return fail(18);
 // Float WAV with a valid first stereo frame and a non-finite second frame.
 auto floats=bytes;
 floats[20]=3;floats[29]=220;floats[30]=5;floats[32]=8;floats[34]=32;
 floats.resize(44);
 u32(floats,0x40000000);u32(floats,0xc0000000);
 u32(floats,0x7fc00000);u32(floats,0x7f800000);
 WavStreamDecoder single(1);
 ring.reset();
 if(!write_fixture(floats)||!single.open(path.string())||single.pump(ring)!=1)return fail(19);
 float left=0,right=0;
 if(ring.pop_frame(left,right)!=StreamRead::Frame||left!=1||right!=-1)return fail(20);
 if(single.pump(ring)!=0||!ring.finished()||ring.available_frames())return fail(21);
 single.close();
 auto extended=bytes;
 extended[4]=76;extended[16]=40;extended[20]=0xfe;extended[21]=0xff;
 const std::uint8_t extension[]={22,0,16,0,3,0,0,0,1,0,0,0,0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
 extended.insert(extended.begin()+36,extension,extension+24);
 if(!write_fixture(extended)||!decoder.open(path))return fail(22);
 decoder.close();extended[59]^=1;
 if(!write_fixture(extended)||decoder.open(path))return fail(23);
 // An odd-sized trailing chunk must include its RIFF padding byte.
 auto unpadded=bytes;
 tag(unpadded,"JUNK");u32(unpadded,1);unpadded.push_back(0);
 unpadded[4]=61;
 if(!write_fixture(unpadded)||decoder.open(path))return fail(26);
 unpadded.push_back(0);unpadded[4]=62;
 if(!write_fixture(unpadded)||!decoder.open(path))return fail(27);
 decoder.close();
 std::error_code ec;std::filesystem::remove(path,ec);
 return 0;
}
