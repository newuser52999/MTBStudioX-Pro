#include "../Source/Core/kokoro_speech_provider.hpp"
#include <cstdint>
#include <vector>
using namespace mtb::audio;
using namespace mtb::audio::kokoro;
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(s[i]));}
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(static_cast<std::uint8_t>(v&255));b.push_back(static_cast<std::uint8_t>((v>>8)&255));}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>((v>>(8*i))&255));}
static std::vector<std::uint8_t> mono_wav(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");u32(b,40);tag(b,"WAVE");tag(b,"fmt ");u32(b,16);
 u16(b,1);u16(b,1);u32(b,24000);u32(b,48000);u16(b,2);u16(b,16);
 tag(b,"data");u32(b,4);u16(b,8192);u16(b,static_cast<unsigned>(static_cast<std::int16_t>(-8192)));return b;
}
int main(){
 bool called=false;
 KokoroSpeechProvider disabled([&](const KokoroSynthesisRequest&,std::vector<std::uint8_t>&){called=true;return true;});
 std::vector<std::uint8_t> disabled_output;
 if(disabled.available()||disabled.synthesize({},disabled_output)||called)return 1;
 KokoroSpeechProvider provider([&](const KokoroSynthesisRequest& request,std::vector<std::uint8_t>& out){
  called=request.text=="Hello"&&request.language=="a"&&request.voice=="af_heart"&&request.speed==1.0F;
  out=mono_wav();return true;
 },true);
 if(!provider.available()||provider.kind()!=SpeechProviderKind::Local)return 2;
 SpeechGenerationService service;service.set_local_provider(&provider);
 service.set_routing_mode(SpeechRoutingMode::LocalOnly);
 SpeechRequest request;request.text="Hello";request.locale="en-US";request.voice_id="af_heart";request.output_name="Audio/hello.wav";
 const auto result=service.generate(request);
 if(!called||!result||result.used_online||result.provider!=SpeechProviderKind::Local)return 3;
 request.voice_id="../bad";
 if(service.generate(request))return 4;
 return 0;
}