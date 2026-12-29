#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string_view>

namespace mtb::media {
// Some readers rebase decoded audio to zero and discard a leading empty
// edit. Read only the first sound track's placement. Never scan payload
// bytes for tags or allocate according to an untrusted box size.
class Mp4AudioTiming {
 struct Box {std::uint64_t begin=0,end=0;};
 std::ifstream input_;
 std::vector<unsigned char> small_file_;
 std::string_view memory_;
 std::uint64_t samples_=0;
 unsigned remaining_=8192;
 bool read(Box box,std::uint64_t offset,unsigned char* out,unsigned count){
  if(offset>box.end-box.begin||count>box.end-box.begin-offset)return false;
  if(!memory_.empty()){
   const auto pos=box.begin+offset;
   if(pos>memory_.size()||count>memory_.size()-pos)return false;
   std::memcpy(out,memory_.data()+static_cast<std::size_t>(pos),count);
   return true;
  }
  if(!small_file_.empty()){
   const auto pos=box.begin+offset;
   if(pos>small_file_.size()||count>small_file_.size()-pos)return false;
   std::memcpy(out,small_file_.data()+static_cast<std::size_t>(pos),count);
   return true;
  }
  input_.seekg(static_cast<std::streamoff>(box.begin+offset));
  return bool(input_.read(reinterpret_cast<char*>(out),count));
 }
 static std::uint64_t number(const unsigned char* b,unsigned n=4){
  std::uint64_t result=0;
  for(unsigned i=0;i<n;++i)result=result*256+b[i];
  return result;
 }
 bool find(Box parent,const char* name,Box& result){
  while(remaining_&&parent.end-parent.begin>=8){
   --remaining_;
   unsigned char h[16]{};
   if(!read(parent,0,h,8))return false;
   auto size=number(h);
   unsigned header=8;
   if(size==1){
    if(!read(parent,8,h+8,8))return false;
    size=number(h+8,8);header=16;
   }else if(!size)size=parent.end-parent.begin;
   if(size<header||size>parent.end-parent.begin)return false;
   if(!std::memcmp(h+4,name,4)){
    result={parent.begin+header,parent.begin+size};
    return true;
   }
   parent.begin+=size;
  }
  return false;
 }
public:
 // Units of 100 ns, matching Media Foundation. Unsupported layouts leave
 // decoder timestamps authoritative.
 std::uint64_t samples()const{return samples_;}
 std::int64_t leading_silence(const std::filesystem::path& file,unsigned rate){
  samples_=0;remaining_=8192;small_file_.clear();memory_={};
  if(input_.is_open())input_.close();
  input_.open(file,std::ios::binary|std::ios::ate);
  const std::streamoff size=input_.tellg();
  if(size<8)return 0;
  if(size<=1048576){
   small_file_.resize(static_cast<std::size_t>(size));
   input_.seekg(0);
   if(!input_.read(reinterpret_cast<char*>(small_file_.data()),size)){
    small_file_.clear();
    return 0;
   }
   input_.close();
  }
  return parse(static_cast<std::uint64_t>(size),rate);
 }
 std::int64_t leading_silence_memory(std::string_view bytes,unsigned rate){
  samples_=0;remaining_=8192;small_file_.clear();
  if(input_.is_open())input_.close();
  memory_=bytes;
  const auto result=parse(bytes.size(),rate);
  memory_={};
  return result;
 }
private:
 std::int64_t parse(std::uint64_t size,unsigned rate){
  if(size<8)return 0;
  Box movie,header,track;
  unsigned char data[28]{};
  if(!find({0,static_cast<std::uint64_t>(size)},"moov",movie)||
     !find(movie,"mvhd",header)||!read(header,0,data,1)||data[0]>1||
     !read(header,data[0]?20:12,data,4))return 0;
  const auto scale=number(data);
  if(!scale)return 0;
  while(find(movie,"trak",track)){
   movie.begin=track.end;
   Box media,handler,edits,list;
   if(!find(track,"mdia",media)||!find(media,"hdlr",handler)||
      !read(handler,8,data,4)||std::memcmp(data,"soun",4))continue;
   if(!find(track,"edts",edits)||!find(edits,"elst",list)||
      !read(list,0,data,8)||data[0]>1||number(data+4)!=2)return 0;
   const unsigned width=data[0]?8:4;
   const unsigned entry=2*width+4;
   if(!read(list,8,data,entry)||number(data+2*width)!=65536)return 0;
   for(unsigned i=0;i<width;++i)if(data[width+i]!=255)return 0;
   const auto delay=number(data,width);
   if(!delay||delay>86400*scale||!read(list,8+entry,data,entry)||
      !number(data,width)||(data[width]&128)||number(data+2*width)!=65536)return 0;
   // Only infer a whole missing packet for untrimmed constant-size
   // 1024-sample AAC frames, with the track timescale equal to its rate.
   Box mdhd,minf,stbl,stsd,stts;
   if(!number(data+width,width)&&find(media,"mdhd",mdhd)&&read(mdhd,0,data,1)&&
      data[0]<=1&&read(mdhd,data[0]?20:12,data,4)&&number(data)==rate&&
      find(media,"minf",minf)&&find(minf,"stbl",stbl)&&find(stbl,"stsd",stsd)&&
      read(stsd,12,data,4)&&!std::memcmp(data,"mp4a",4)&&find(stbl,"stts",stts)&&
      read(stts,4,data,12)&&number(data)==1&&number(data+8)==1024)
    samples_=number(data+4)*1024;
   return static_cast<std::int64_t>((delay/scale)*10000000+
          ((delay%scale)*10000000+scale/2)/scale);
  }
  return 0;
 }
};
}
