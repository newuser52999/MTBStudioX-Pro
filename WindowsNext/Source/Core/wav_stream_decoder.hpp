#pragma once
#include "audio_stream_buffer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

namespace mtb::audio {
class WavStreamDecoder {
 std::ifstream file_;
 std::uint64_t data_remaining_=0,data_offset_=0,total_frames_=0;
 std::uint16_t encoding_=0,bits_=0,channels_=0,block_align_=0;
 unsigned sample_rate_=0;
 std::size_t chunk_frames_=2048;
 std::vector<std::uint8_t> bytes_;
 std::vector<float> decoded_;
 bool opened_=false,finished_=false,failed_=false;
 static std::uint16_t u16(const std::uint8_t* p){return std::uint16_t(p[0])|(std::uint16_t(p[1])<<8);}
 static std::uint32_t u32(const std::uint8_t* p){return std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);}
 static bool tag(const std::uint8_t* p,const char* s){return p[0]==s[0]&&p[1]==s[1]&&p[2]==s[2]&&p[3]==s[3];}
 float decode_sample(const std::uint8_t* p)const{
  if(encoding_==3){float v=0;std::memcpy(&v,p,4);return v;}
  if(bits_==8)return (float(int(p[0])-128))/128.0f;
  if(bits_==16)return float(static_cast<std::int16_t>(u16(p)))/32768.0f;
  if(bits_==24){std::int32_t v=std::int32_t(p[0])|(std::int32_t(p[1])<<8)|(std::int32_t(p[2])<<16);if(v&0x800000)v|=~0xffffff;return float(v)/8388608.0f;}
  return float(double(static_cast<std::int32_t>(u32(p)))/2147483648.0);
 }
public:
 explicit WavStreamDecoder(std::size_t chunk_frames=2048):chunk_frames_(std::max<std::size_t>(1,std::min<std::size_t>(chunk_frames,65536))){}
 bool open(const std::filesystem::path& path){
  close();file_.open(path,std::ios::binary);if(!file_)return false;
  std::uint8_t header[12]{};if(!file_.read(reinterpret_cast<char*>(header),12)||!tag(header,"RIFF")||!tag(header+8,"WAVE")){close();return false;}
  const std::uint64_t riff_end=std::uint64_t(u32(header+4))+8;
  // Seeking beyond EOF may succeed. Check physical length before accepting chunks.
  file_.seekg(0,std::ios::end);
  const std::streamoff length=file_.tellg();
  if(length<12||riff_end<12||riff_end>static_cast<std::uint64_t>(length)){close();return false;}
  file_.seekg(12,std::ios::beg);
  bool have_fmt=false,have_data=false;std::uint64_t data_offset=0;
  while(file_&&static_cast<std::uint64_t>(file_.tellg())+8<=riff_end){
   std::uint8_t chunk[8]{};if(!file_.read(reinterpret_cast<char*>(chunk),8))break;
   const auto size=std::uint64_t(u32(chunk+4));const auto begin=static_cast<std::uint64_t>(file_.tellg());
   if(begin+size>riff_end){close();return false;}
   if(tag(chunk,"fmt ")){
    if(size<16||size>4096||have_fmt){close();return false;}
    std::vector<std::uint8_t> fmt(static_cast<std::size_t>(size));
    if(!file_.read(reinterpret_cast<char*>(fmt.data()),static_cast<std::streamsize>(fmt.size()))){close();return false;}
    encoding_=u16(fmt.data());channels_=u16(fmt.data()+2);sample_rate_=u32(fmt.data()+4);
    block_align_=u16(fmt.data()+12);bits_=u16(fmt.data()+14);
    if(encoding_==0xfffe){
     static constexpr std::uint8_t guid_tail[]={0,0,0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
     if(size<40||u16(fmt.data()+16)<22||std::uint64_t(u16(fmt.data()+16))+18>size||
        std::memcmp(fmt.data()+26,guid_tail,sizeof(guid_tail))!=0){close();return false;}
     encoding_=u16(fmt.data()+24);
    }
    have_fmt=true;
   }else if(tag(chunk,"data")){
    if(have_data){close();return false;}
    data_offset=begin;data_remaining_=size;have_data=true;
   }
   const auto next=begin+size+(size&1u);
   if(next>riff_end){close();return false;}
   file_.clear();file_.seekg(static_cast<std::streamoff>(next));
  }
  if(!have_fmt||!have_data||!(channels_==1||channels_==2)||sample_rate_<8000||sample_rate_>192000||
     !((encoding_==1&&(bits_==8||bits_==16||bits_==24||bits_==32))||(encoding_==3&&bits_==32))||
     block_align_!=channels_*(bits_/8)||block_align_==0||data_remaining_%block_align_){close();return false;}
  const auto bytes_per_sample=bits_/8;
  if(bytes_per_sample==0||data_remaining_/block_align_==0){close();return false;}
  bytes_.resize(chunk_frames_*block_align_);decoded_.resize(chunk_frames_*channels_);
  file_.clear();file_.seekg(static_cast<std::streamoff>(data_offset));
  if(!file_){close();return false;}
  data_offset_=data_offset;
  total_frames_=data_remaining_/block_align_;
  opened_=true;finished_=false;return true;
 }
 std::uint64_t frames()const{return total_frames_;}
 std::uint64_t duration_ms()const{return sample_rate_?(total_frames_*1000+sample_rate_-1)/sample_rate_:0;}
 bool failed()const{return failed_;}
 // Absolute, sample-accurate positioning. Bound the last decode chunk to the
 // exclusive end of a trimmed region even between timeline clock updates.
 bool select_ms(std::uint64_t start,std::uint64_t end=0){
  if(!opened_||start>=duration_ms()||(end&&end<=start))return false;
  const auto first=start*sample_rate_/1000;
  const auto last=!end||end>=duration_ms()?total_frames_:end*sample_rate_/1000;
  file_.clear();
  file_.seekg(static_cast<std::streamoff>(data_offset_+first*block_align_));
  if(!file_)return false;
  data_remaining_=(last-first)*block_align_;
  failed_=finished_=false;
  return true;
 }
 unsigned sample_rate()const{return sample_rate_;}
 unsigned channels()const{return channels_;}
 bool opened()const{return opened_;}
 bool finished()const{return finished_;}
 // Call from a background worker; never from the real-time audio render thread.
 std::size_t pump(AudioStreamBuffer& destination){
  if(!opened_||finished_||!destination.valid()||destination.channels()!=channels_)return 0;
  const auto frames=std::min({chunk_frames_,destination.free_frames(),static_cast<std::size_t>(data_remaining_/block_align_)});
  if(!frames)return 0;
  const auto byte_count=frames*block_align_;
  if(!file_.read(reinterpret_cast<char*>(bytes_.data()),static_cast<std::streamsize>(byte_count))){failed_=finished_=true;destination.finish();return 0;}
  const auto bytes_per_sample=bits_/8;
  for(std::size_t i=0;i<frames*channels_;++i){
   const auto* p=bytes_.data()+i*bytes_per_sample;
   const float value=decode_sample(p);
   if(!std::isfinite(value)){failed_=finished_=true;destination.finish();return 0;}
   decoded_[i]=std::max(-1.0f,std::min(1.0f,value));
  }
  const auto pushed=destination.push(decoded_.data(),frames);
  data_remaining_-=pushed*block_align_;
  if(data_remaining_==0){finished_=true;destination.finish();}
  return pushed;
 }
 void close(){
  if(file_.is_open())file_.close();
  total_frames_=data_offset_=0;failed_=false;
  data_remaining_=0;encoding_=bits_=channels_=block_align_=0;sample_rate_=0;opened_=false;finished_=false;
  bytes_.clear();decoded_.clear();
 }
};
} // namespace mtb::audio
