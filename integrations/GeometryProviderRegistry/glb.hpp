#pragma once
#include <cstdint>
#include <vector>
#include <cstddef>
namespace mtb::geometry {
inline std::uint32_t glb_u32(const std::vector<unsigned char>& b,std::size_t p){
 return std::uint32_t(b[p])|(std::uint32_t(b[p+1])<<8)|(std::uint32_t(b[p+2])<<16)|(std::uint32_t(b[p+3])<<24);
}
inline bool glb_container_valid(const std::vector<unsigned char>& b,std::size_t limit=128u*1024u*1024u){
 if(b.size()<24||b.size()>limit||glb_u32(b,0)!=0x46546c67||glb_u32(b,4)!=2||glb_u32(b,8)!=b.size())return false;
 std::size_t p=12; bool json=false,bin=false;
 while(p<b.size()){
  if(b.size()-p<8)return false;
  auto n=glb_u32(b,p),t=glb_u32(b,p+4);p+=8;
  if(n%4||n>b.size()-p)return false;
  if(!json){if(t!=0x4e4f534a||n==0)return false;json=true;}
  else {if(t!=0x004e4942||bin)return false;bin=true;}
  p+=n;
 }
 return json;
}
}
