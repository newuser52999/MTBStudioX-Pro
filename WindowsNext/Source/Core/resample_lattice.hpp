#pragma once
// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Shared integer RGBA8 sampling lattice: area on shrinking axes, linear on
// growing axes. Global coordinates make tile boundaries identical to a full image.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>
namespace mtb::upscale {
inline constexpr unsigned master_axis_limit=32768;
struct Extent { unsigned w=0,h=0; };
struct Region { unsigned x=0,y=0,w=0,h=0; };
inline bool valid_extent(Extent e){return e.w&&e.h&&e.w<=master_axis_limit&&e.h<=master_axis_limit;}
inline bool contains(Extent e,Region r){
 return valid_extent(e)&&r.w&&r.h&&r.x<e.w&&r.y<e.h&&r.w<=e.w-r.x&&r.h<=e.h-r.y;
}
inline std::uint64_t rgba_bytes(Extent e){return valid_extent(e)?std::uint64_t(e.w)*e.h*4:0;}
struct AxisFootprint {
 unsigned first=0,last=0;
 std::uint64_t denom=0,left=0,right=0,unit=0,initial=0;
 bool area=false;
 std::uint64_t weight(unsigned i) const {
  if(i<first||i>last)return 0;
  if(!area)return first==last?denom:(i==first?initial:denom-initial);
  return (std::min)(right,std::uint64_t(i+1u)*unit)-(std::max)(left,std::uint64_t(i)*unit);
 }
};
// Precondition: valid nonzero axes and k<dst.
inline AxisFootprint footprint(unsigned src,unsigned dst,unsigned k){
 if(src>dst){
  const auto l=std::uint64_t(k)*src,r=l+src;
  return {static_cast<unsigned>(l/dst),static_cast<unsigned>((r-1)/dst),src,l,r,dst,0,true};
 }
 const auto den=2ull*dst,n=(2ull*k+1)*src;
 if(n<=dst)return {0,0,den};
 const auto q=n-dst;
 const auto i=static_cast<unsigned>(q/den);
 if(i>=src-1||q%den==0)return {(std::min)(i,src-1),(std::min)(i,src-1),den};
 return {i,i+1,den,0,0,0,den-q%den,false};
}
inline Region needed_region(Extent src,Extent dst,Region out){
 if(!valid_extent(src)||!contains(dst,out))return {};
 const auto x=footprint(src.w,dst.w,out.x),xx=footprint(src.w,dst.w,out.x+out.w-1);
 const auto y=footprint(src.h,dst.h,out.y),yy=footprint(src.h,dst.h,out.y+out.h-1);
 return {x.first,y.first,xx.last-x.first+1,yy.last-y.first+1};
}
inline bool covers(Region outer,Region inner){
 return outer.w&&outer.h&&inner.w&&inner.h&&outer.x<=inner.x&&outer.y<=inner.y&&
        std::uint64_t(inner.x)+inner.w<=std::uint64_t(outer.x)+outer.w&&
        std::uint64_t(inner.y)+inner.h<=std::uint64_t(outer.y)+outer.h;
}
inline std::uint8_t rounded_channel(std::uint64_t n,std::uint64_t d){
 return static_cast<std::uint8_t>(d?(n+d/2)/d:0);
}
inline bool sample_region(Extent src,Extent dst,Region in,Region out,
 const std::vector<std::uint8_t>& pixels,std::vector<std::uint8_t>& result,bool alpha_weight){
 if(!contains(src,in)||!contains(dst,out)||!covers(in,needed_region(src,dst,out))||
    pixels.size()!=rgba_bytes({in.w,in.h})||&pixels==&result)return false;
 try{
  result.resize(static_cast<std::size_t>(rgba_bytes({out.w,out.h})));
  // Keep the proven specialized 2x and shrinking-area kernels as fast
  // branches of this same sampler, not copies in legacy call sites.
  if(alpha_weight&&dst.w==2*src.w&&dst.h==2*src.h){
   const auto adjacent=[](unsigned k,unsigned n){
    if(k%2)return (std::min)(k/2+1,n-1);
    return k?k/2-1:0u;
   };
   for(unsigned y=0;y<out.h;++y)for(unsigned x=0;x<out.w;++x){
    const unsigned gx=out.x+x,gy=out.y+y,i=gx/2,j=gy/2,u=adjacent(gx,src.w),v=adjacent(gy,src.h);
    unsigned rgb[3]{},opacity=0;
    const auto add=[&](unsigned a,unsigned b,unsigned w){
     const auto* q=&pixels[(std::size_t(b-in.y)*in.w+a-in.x)*4];
     w*=q[3];opacity+=w;
     for(unsigned c=0;c<3;++c)rgb[c]+=w*q[c];
    };
    add(i,j,9);add(i,v,3);add(u,j,3);add(u,v,1);
    auto* q=&result[(std::size_t(y)*out.w+x)*4];
    for(unsigned c=0;c<3;++c)q[c]=static_cast<std::uint8_t>(opacity?(rgb[c]+opacity/2)/opacity:0);
    q[3]=static_cast<std::uint8_t>((opacity+8)/16);
   }
   return true;
  }
  if(src.w>dst.w&&src.h>dst.h){
   for(unsigned y=0;y<out.h;++y){
    const unsigned top=(out.y+y)*src.h,bottom=top+src.h;
    for(unsigned x=0;x<out.w;++x){
     const unsigned left=(out.x+x)*src.w,right=left+src.w;
     std::uint64_t rgb[3]{},opacity=0;
     for(unsigned j=top/dst.h;j*dst.h<bottom;++j){
      const auto h=(std::min)(bottom,(j+1)*dst.h)-(std::max)(top,j*dst.h);
      for(unsigned i=left/dst.w;i*dst.w<right;++i){
       const auto w=(std::min)(right,(i+1)*dst.w)-(std::max)(left,i*dst.w);
       const auto* q=&pixels[(std::size_t(j-in.y)*in.w+i-in.x)*4];
       const std::uint64_t area=std::uint64_t(w)*h;
       opacity+=area*q[3];
       const auto weight=alpha_weight?area*q[3]:area;
       for(unsigned c=0;c<3;++c)rgb[c]+=weight*q[c];
      }
     }
     auto* q=&result[(std::size_t(y)*out.w+x)*4];
     const std::uint64_t denom=std::uint64_t(src.w)*src.h;
     for(unsigned c=0;c<3;++c)q[c]=rounded_channel(rgb[c],alpha_weight?opacity:denom);
     q[3]=rounded_channel(opacity,denom);
    }
   }
   return true;
  }
  // Integer sample weights bounded by (2*32768)^2; even RGBA alpha-weighted
  // 255^2 accumulation fits in uint64. No floating-point frame-loop drift.
  for(unsigned y=0;y<out.h;++y){
   const auto fy=footprint(src.h,dst.h,out.y+y);
   for(unsigned x=0;x<out.w;++x){
    const auto fx=footprint(src.w,dst.w,out.x+x);
    auto* p=&result[(std::size_t(y)*out.w+x)*4];
    if(src.w==dst.w&&src.h==dst.h){
     const auto* q=&pixels[(std::size_t(out.y+y-in.y)*in.w+out.x+x-in.x)*4];
     std::copy_n(q,4,p);continue;
    }
    std::uint64_t rgb[3]{},opacity=0;
    for(unsigned j=fy.first;j<=fy.last;++j){
     const auto wy=fy.weight(j);
     for(unsigned i=fx.first;i<=fx.last;++i){
      const auto w=wy*fx.weight(i);
      const auto* q=&pixels[(std::size_t(j-in.y)*in.w+i-in.x)*4];
      opacity+=w*q[3];
      const auto a=alpha_weight?w*q[3]:w;
      for(unsigned c=0;c<3;++c)rgb[c]+=a*q[c];
     }
    }
    const auto denom=fx.denom*fy.denom;
    for(unsigned c=0;c<3;++c)p[c]=rounded_channel(rgb[c],alpha_weight?opacity:denom);
    p[3]=rounded_channel(opacity,denom);
   }
  }
  return true;
 }catch(...){return false;}
}
}
