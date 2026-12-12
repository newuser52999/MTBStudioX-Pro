#pragma once
#include "audio_service.hpp"
#include <cstdint>
#include <cstring>
#include <cmath>
#include <limits>
#include <vector>

namespace mtb::audio {
enum class WavSampleEncoding : std::uint8_t { Pcm, Float32 };
struct DecodedWav {
 AudioFormat format{};
 WavSampleEncoding encoding=WavSampleEncoding::Pcm;
 std::vector<float> samples;
};
namespace wav_detail {
inline std::uint16_t u16(const std::uint8_t* p){return std::uint16_t(p[0])|(std::uint16_t(p[1])<<8);}
inline std::uint32_t u32(const std::uint8_t* p){return std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);}
inline bool tag(const std::uint8_t* p,const char* s){return p[0]==s[0]&&p[1]==s[1]&&p[2]==s[2]&&p[3]==s[3];}
}
inline bool decode_wav(const std::vector<std::uint8_t>& bytes,DecodedWav& destination,
                       std::size_t max_samples=64u*1024u*1024u){
 using namespace wav_detail;
 if(bytes.size()<12||!tag(bytes.data(),"RIFF")||!tag(bytes.data()+8,"WAVE"))return false;
 const std::uint64_t riff_end=std::uint64_t(u32(bytes.data()+4))+8;
 if(riff_end>bytes.size()||riff_end<12)return false;
 std::uint16_t encoding=0,channels=0,bits=0,block_align=0;
 std::uint32_t rate=0;const std::uint8_t* data=nullptr;std::size_t data_size=0;
 bool have_fmt=false,have_data=false;
 for(std::size_t pos=12;pos+8<=riff_end;){
  const auto size=std::uint64_t(u32(bytes.data()+pos+4));
  const auto begin=pos+8,end=std::uint64_t(begin)+size;
  if(end>riff_end)return false;
  if(tag(bytes.data()+pos,"fmt ")){
   if(size<16||have_fmt)return false;
   encoding=u16(bytes.data()+begin);channels=u16(bytes.data()+begin+2);
   rate=u32(bytes.data()+begin+4);block_align=u16(bytes.data()+begin+12);bits=u16(bytes.data()+begin+14);
   if(encoding==0xfffe&&size>=40)encoding=u16(bytes.data()+begin+24);
   have_fmt=true;
  }else if(tag(bytes.data()+pos,"data")){
   if(have_data)return false;
   data=bytes.data()+begin;data_size=static_cast<std::size_t>(size);have_data=true;
  }
  pos=static_cast<std::size_t>(end+(size&1u));
 }
 if(!have_fmt||!have_data||channels==0||rate<8000||rate>192000||
    !(channels==1||channels==2||channels==4||channels==6||channels==8))return false;
 if(!((encoding==1&&(bits==8||bits==16||bits==24||bits==32))||(encoding==3&&bits==32)))return false;
 const unsigned bytes_per_sample=bits/8;
 if(block_align!=channels*bytes_per_sample||!block_align||data_size%block_align)return false;
 const std::size_t sample_count=data_size/bytes_per_sample;
 if(sample_count>max_samples)return false;
 DecodedWav result;result.encoding=(encoding==3?WavSampleEncoding::Float32:WavSampleEncoding::Pcm);result.format.sample_rate=rate;result.format.channels=channels;
 result.format.frames_per_buffer=512;result.format.sample_format=SampleFormat::Float32;
 result.samples.resize(sample_count);
 for(std::size_t i=0;i<sample_count;++i){
  const auto* p=data+i*bytes_per_sample;float value=0;
  if(encoding==3){std::memcpy(&value,p,4);if(!std::isfinite(value))return false;}
  else if(bits==8)value=(float(int(p[0])-128))/128.0f;
  else if(bits==16){const auto raw=static_cast<std::int16_t>(u16(p));value=float(raw)/32768.0f;}
  else if(bits==24){std::int32_t raw=std::int32_t(p[0])|(std::int32_t(p[1])<<8)|(std::int32_t(p[2])<<16);if(raw&0x800000)raw|=~0xffffff;value=float(raw)/8388608.0f;}
  else {const auto raw=static_cast<std::int32_t>(u32(p));value=float(double(raw)/2147483648.0);}
  result.samples[i]=(std::max)(-1.0f,(std::min)(1.0f,value));
 }
 destination=std::move(result);return true;
}
} // namespace mtb::audio
