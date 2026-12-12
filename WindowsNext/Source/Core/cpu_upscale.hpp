#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <algorithm>
#include <cmath>
namespace mtb::upscale {
inline bool resize_rgba(const std::vector<std::uint8_t>& src,unsigned w,unsigned h,unsigned dw,unsigned dh,std::vector<std::uint8_t>& dst){
 if(!w||!h||!dw||!dh||w>16384||h>16384||dw>16384||dh>16384)return false;
 if(src.size()!=std::size_t(w)*h*4)return false;
 try{
 std::vector<std::uint8_t> out(std::size_t(dw)*dh*4);
 for(unsigned y=0;y<dh;++y)for(unsigned x=0;x<dw;++x){
 double sx=std::clamp((x+0.5)*w/dw-0.5,0.0,double(w-1)),sy=std::clamp((y+0.5)*h/dh-0.5,0.0,double(h-1));
 unsigned x0=unsigned(sx),y0=unsigned(sy),x1=std::min(x0+1,w-1),y1=std::min(y0+1,h-1);
 double fx=sx-x0,fy=sy-y0;
 for(unsigned c=0;c<4;++c){auto p=[&](unsigned a,unsigned b){return double(src[(std::size_t(b)*w+a)*4+c]);};out[(std::size_t(y)*dw+x)*4+c]=std::uint8_t(std::lround((p(x0,y0)*(1-fx)+p(x1,y0)*fx)*(1-fy)+(p(x0,y1)*(1-fx)+p(x1,y1)*fx)*fy));}
 }
 dst.swap(out);return true;
 }catch(...){return false;}
}
}
