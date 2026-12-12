#include "../Source/Core/wav_decoder.hpp"
#include <cstdint>
#include <vector>
using namespace mtb::audio;
static void put16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(v&255);b.push_back((v>>8)&255);}
static void put32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back((v>>(8*i))&255);}
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(s[i]);}
static std::vector<std::uint8_t> wav16(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");put32(b,40);tag(b,"WAVE");tag(b,"fmt ");put32(b,16);
 put16(b,1);put16(b,2);put32(b,48000);put32(b,192000);put16(b,4);put16(b,16);
 tag(b,"data");put32(b,4);put16(b,32767);put16(b,static_cast<unsigned short>(-32768));return b;
}
int main(){
 auto bytes=wav16();DecodedWav decoded;
 if(!decode_wav(bytes,decoded)||decoded.format.sample_rate!=48000||decoded.format.channels!=2||decoded.samples.size()!=2)return 1;
 if(decoded.samples[0]<0.99f||decoded.samples[1]>-0.99f)return 2;
 auto bad=bytes;bad[0]='X';if(decode_wav(bad,decoded))return 3;
 bad=bytes;bad[40]=3;if(decode_wav(bad,decoded))return 4;
 if(decode_wav(bytes,decoded,1))return 5;
 return 0;
}
