#pragma once
#include "model_surface.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace mtb::model {
// ByteAddressBuffer layout shared with dx12_model.hpp. Offsets are in bytes.
// Each image has width, height, last LOD and a pair of offsets per level
// (linear data, sRGB color). Both views share the original pixels.
namespace mip {
struct Transfer {
 std::array<unsigned,256> linear{};
 std::array<unsigned,4096> srgb{};
 Transfer(){
  for(unsigned i=0;i<linear.size();++i){
   const double v=i/255.;
   linear[i]=unsigned(.5+4095*(v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4)));
  }
  for(unsigned i=0;i<srgb.size();++i){
   const double v=i/4095.;
   srgb[i]=unsigned(.5+255*(v<=.0031308?12.92*v:1.055*std::pow(v,1/2.4)-.055));
  }
 }
};

inline unsigned reduce(const unsigned* pixels,unsigned w,unsigned h,unsigned x,unsigned y,bool color){
 static const Transfer transfer;
 const unsigned cols=std::max(1u,w/2),rows=std::max(1u,h/2);
 const unsigned left=x*w,right=left+w,top=y*h,bottom=top+h;
 // Integrate the whole footprint, including partial edge pixels for odd sizes.
 std::uint64_t sum[3]={};
 for(unsigned j=top/rows;j*rows<bottom;++j){
  const unsigned dy=std::min(bottom,(j+1)*rows)-std::max(top,j*rows);
  for(unsigned i=left/cols;i*cols<right;++i){
   const unsigned dx=std::min(right,(i+1)*cols)-std::max(left,i*cols);
   const std::uint64_t weight=dx*dy;
   unsigned src=pixels[j*w+i];
   for(unsigned c=0;c<3;++c,src>>=8)
    sum[c]+=weight*(color?transfer.linear[src&255]:src&255);
  }
 }
 const unsigned area=w*h;
 unsigned out=0xff000000u;
 for(unsigned c=0;c<3;++c){
  const auto value=unsigned((sum[c]+area/2)/area);
  out|=(color?transfer.srgb[value]:value)<<(8*c);
 }
 return out;
}
} // namespace mip

inline bool pack_textures(const std::vector<Vertex>& mesh,const std::vector<Texture>& textures,
                          std::vector<unsigned>& packed){
 static_assert(sizeof(unsigned)==4);
 if(textures.size()>64)return false;
 std::array<unsigned,65> usage{};
 for(const auto& v:mesh){
  const auto& s=v.surface;
  if(std::max({s.colorMap,s.normalMap,s.mrMap,s.aoMap})>textures.size())return false;
  usage[s.colorMap]|=2;
  usage[s.normalMap]|=1;usage[s.mrMap]|=1;usage[s.aoMap]|=1;
 }
 std::size_t bytes=0,words=textures.size()+7;
 for(std::size_t i=0;i<textures.size();++i){
  const auto& t=textures[i];
  if(!t.width||!t.height||t.width>8192||t.height>8192||
     t.rgba.size()!=std::size_t(t.width)*t.height*4||(bytes+=t.rgba.size())>64u*1024*1024)return false;
  words+=5+t.rgba.size()/4;
  for(unsigned w=t.width,h=t.height;w>1||h>1;){
   w=std::max(1u,w/2);h=std::max(1u,h/2);
   words+=2+w*h*(usage[i+1]==3?2:1);
  }
 }
 packed.clear();packed.reserve(words);packed.resize(textures.size()+1);
 // A white 1x1 fallback keeps speculative shader reads valid.
 packed[0]=unsigned(packed.size()*4);
 const unsigned white=packed[0]+20;
 packed.insert(packed.end(),{1u,1u,0u,white,white,0xffffffffu});
 unsigned id=0;
 for(const auto& t:textures){
  unsigned levels=1;
  for(unsigned d=std::max(t.width,t.height);d>1;d/=2)++levels;
  const auto header=packed.size();
  packed[++id]=unsigned(header*4);
  packed.insert(packed.end(),{t.width,t.height,levels-1});
  packed.resize(header+3+2*levels);
  const auto base=packed.size();
  packed[header+3]=packed[header+4]=unsigned(base*4);
  packed.resize(base+t.rgba.size()/4);
  std::memcpy(packed.data()+base,t.rgba.data(),t.rgba.size());
  const unsigned views=usage[id]?usage[id]:1;
  unsigned w=t.width,h=t.height;
  for(unsigned level=1;level<levels;++level){
   const auto slot=header+3+2*level;
   const unsigned cols=std::max(1u,w/2),rows=std::max(1u,h/2);
   for(unsigned view=0;view<2;++view){
    if(!(views&(1u<<view)))continue;
    const auto dst=packed.size();
    packed[slot+view]=unsigned(dst*4);
    packed.resize(dst+cols*rows);
    const unsigned* src=packed.data()+packed[slot+view-2]/4;
    for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<cols;++x)
     packed[dst+y*cols+x]=mip::reduce(src,w,h,x,y,view==1);
   }
   if(views==1)packed[slot+1]=packed[slot];
   if(views==2)packed[slot]=packed[slot+1];
   w=cols;h=rows;
  }
 }
 return packed.size()==words;
}
}
