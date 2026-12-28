// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
#include "../Source/Core/upscale_runtime.hpp"
#include "../Source/Core/area_resize.hpp"
#include <cstdio>
#include <random>
#include <cstring>
using namespace mtb::upscale;
using Bytes=std::vector<std::uint8_t>;
static unsigned checks=0,failed=0;
#define CHECK(x) do{++checks;if(!(x)){++failed;if(failed<20)std::fprintf(stderr,"FAIL:%d: %s\n",__LINE__,#x);}}while(0)
static Bytes pattern(Extent e){Bytes b(static_cast<std::size_t>(rgba_bytes(e)));for(std::size_t i=0;i<b.size();++i)b[i]=static_cast<std::uint8_t>((i*29+i/13)%256);return b;}
static ResolutionReceipt render(const ResolutionPlan& p,const Bytes& src,Bytes& visible,int fail_after=-1,bool cancel=false){
 auto s=p.request.source,d=p.request.target;
 Bytes staged;int written=0;
 RegionReader read=[&](Region r,std::uint8_t* bytes,std::size_t count){
  if(count!=rgba_bytes({r.w,r.h}))return false;
  for(unsigned y=0;y<r.h;++y)std::memcpy(bytes+std::size_t(y)*r.w*4,src.data()+(std::size_t(r.y+y)*s.w+r.x)*4,std::size_t(r.w)*4);
  return true;
 };
 RegionSink sink{
  [&](Extent e){if(e.w!=d.w||e.h!=d.h)return false;staged.resize(static_cast<std::size_t>(rgba_bytes(e)));return true;},
  [&](Region r,const std::uint8_t* b,std::size_t count){if(written++==fail_after||count!=rgba_bytes({r.w,r.h}))return false;
   for(unsigned y=0;y<r.h;++y)std::memcpy(staged.data()+(std::size_t(r.y+y)*d.w+r.x)*4,b+std::size_t(y)*r.w*4,std::size_t(r.w)*4);
   return true;},
  [&]{visible.swap(staged);return true;},[&]{staged.clear();}
 };
 return execute_tiles(p,read,sink,[&]{return cancel&&written>=1;});
}
static Bytes reference(Extent s,Extent d,const Bytes& src,bool alpha){
 // Independent scalar, long-double reference coverage / center interpolation.
 Bytes b(static_cast<std::size_t>(rgba_bytes(d)));
 for(unsigned y=0;y<d.h;++y)for(unsigned x=0;x<d.w;++x){
  if(s.w==d.w&&s.h==d.h){auto i=(std::size_t(y)*s.w+x)*4;std::copy_n(src.data()+i,4,b.data()+i);continue;}
  const auto weight=[](unsigned a,unsigned z,unsigned k,unsigned i)->long double{
   if(a>z){auto l=static_cast<long double>(k)*a/z,r=static_cast<long double>(k+1)*a/z;
    return (std::max)(0.L,(std::min)(r,static_cast<long double>(i+1))-(std::max)(l,static_cast<long double>(i)))/(r-l);}
   const auto q=std::clamp((static_cast<long double>(k)+.5L)*a/z-.5L,0.L,static_cast<long double>(a-1));
   return (std::max)(0.L,1.L-std::abs(q-i));
  };
  long double sum[4]{},den=0;
  for(unsigned j=0;j<s.h;++j)for(unsigned i=0;i<s.w;++i){
   auto w=weight(s.w,d.w,x,i)*weight(s.h,d.h,y,j);auto q=src.data()+(std::size_t(j)*s.w+i)*4;
   sum[3]+=w*q[3];auto a=alpha?w*q[3]:w;den+=a;for(unsigned c=0;c<3;++c)sum[c]+=a*q[c];
  }
  auto* p=b.data()+(std::size_t(y)*d.w+x)*4;
  for(unsigned c=0;c<3;++c)p[c]=static_cast<std::uint8_t>(den?std::floor(sum[c]/den+.5L+1e-12L):0);
  p[3]=static_cast<std::uint8_t>(std::floor(sum[3]+.5L+1e-12L));
 }
 return b;
}
int main(int argc,char** argv){
 RequestPlan req;CHECK(req.fps.numerator==30&&req.fps.denominator==1);
 CHECK(resolution_presets[13].size.w==30720&&resolution_presets[13].size.h==17280);
 std::mt19937 rng(423);
 for(unsigned n=0;n<160;++n){
  Extent s{static_cast<unsigned>(1+rng()%13u),static_cast<unsigned>(1+rng()%11u)},d{static_cast<unsigned>(1+rng()%15u),static_cast<unsigned>(1+rng()%13u)};
  auto src=pattern(s);req.source=s;req.target=d;req.tile_edge=static_cast<unsigned>(1+rng()%8u);
  for(bool alpha:{false,true}){
   req.alpha_weight=alpha;auto plan=make_plan(req);CHECK(plan.ok());
   Bytes tiled,one;auto r=render(plan,src,tiled);CHECK(r.ok()&&r.peak_tile_bytes<=plan.max_tile_bytes);
   CHECK(sample_region(s,d,{0,0,s.w,s.h},{0,0,d.w,d.h},src,one,alpha));CHECK(tiled==one);
   auto expected=reference(s,d,src,alpha);CHECK(expected.size()==tiled.size());
   for(std::size_t k=0;k<tiled.size();++k)CHECK(std::abs(int(tiled[k])-int(expected[k]))<=1);
   if(s.w>d.w&&s.h>d.h&&s.w<=5*d.w&&s.h<=5*d.h){Bytes a;CHECK(area_resize(src,s.w,s.h,d.w,d.h,a,alpha)&&a==tiled);}
  }
  Bytes two,native;CHECK(alpha_linear_2x(src,s.w,s.h,two));
  CHECK(sample_region(s,{2*s.w,2*s.h},{0,0,s.w,s.h},{0,0,2*s.w,2*s.h},src,native,true)&&two==native);
 }
 // All presets in both directions, check every tile against its admission bound.
 req.available_bytes=8ull*1024*1024;req.tile_edge=512;
 for(std::size_t i=0;i<14;++i)for(std::size_t j=0;j<14;++j){
  req.source=resolution_presets[i].size;req.target=resolution_presets[j].size;
  auto p=make_plan(req);CHECK(p.ok());std::uint64_t area=0;
  CHECK(each_tile(p,[&](Region in,Region out){area+=std::uint64_t(out.w)*out.h;return contains(req.source,in)&&contains(req.target,out)&&rgba_bytes({in.w,in.h})+rgba_bytes({out.w,out.h})<=p.max_tile_bytes;}));
  CHECK(area==std::uint64_t(req.target.w)*req.target.h);
 }
 // Sample actual 32K coordinates at four edges/corners, no full master in RAM.
 req.source={30720,17280};req.target={3840,2160};
 for(auto out:{Region{0,0,1,1},Region{3839,0,1,1},Region{0,2159,1,1},Region{3839,2159,1,1},Region{1919,1079,2,2}}){
  auto in=needed_region(req.source,req.target,out);
  Bytes src(static_cast<std::size_t>(rgba_bytes({in.w,in.h})),127),dst;
  CHECK(sample_region(req.source,req.target,in,out,src,dst,true));
  CHECK(std::all_of(dst.begin(),dst.end(),[](auto n){return n==127;}));
 }
 // Actual source halos at high-output resolution, including tile edges.
 for(auto out:{Region{0,0,2,2},Region{30718,17278,2,2},Region{15359,8639,2,2}}){
  const Extent from{1280,720},to{30720,17280};
  auto in=needed_region(from,to,out);
  Bytes src(static_cast<std::size_t>(rgba_bytes({in.w,in.h})),173),dst;
  CHECK(sample_region(from,to,in,out,src,dst,true));
  CHECK(std::all_of(dst.begin(),dst.end(),[](auto n){return n==173;}));
 }
 // Optional real 32K downsampling on synthetic tiled source. The complete
 // source never resides in memory. Full output is validated at commit.
 if(argc>1&&std::strcmp(argv[1],"--large")==0){
  auto large=req;large.source={30720,17280};large.target={426,240};
  large.tile_edge=32;large.available_bytes=8ull*1024*1024;
  const auto plan=make_plan(large);CHECK(plan.ok());
  std::uint64_t verified=0;bool committed=false;
  RegionReader read=[](Region, std::uint8_t* b,std::size_t n){std::fill_n(b,n,123);return true;};
  RegionSink sink{[](Extent){return true;},[&](Region r,const std::uint8_t* b,std::size_t n){
   verified+=std::uint64_t(r.w)*r.h;
   return std::all_of(b,b+n,[](auto x){return x==123;});},
   [&]{committed=true;return true;},[&]{committed=false;}};
  const auto r=execute_tiles(plan,read,sink);
  CHECK(r.ok()&&committed&&verified==426ull*240&&r.peak_tile_bytes<=large.available_bytes);
  std::printf("32K->240p synthetic full output: tiles=%llu peak_payload=%llu bytes pixels=%llu\n",
    (unsigned long long)r.tiles,(unsigned long long)r.peak_tile_bytes,(unsigned long long)verified);
 }
 // Actual full-frame 720p->4K and 4K->720p execute through tiles.
 req.source={1280,720};req.target={3840,2160};req.tile_edge=256;
 auto src=pattern(req.source);Bytes up,down;
 auto rr=render(make_plan(req),src,up);CHECK(rr.ok()&&up.size()==rgba_bytes(req.target));
 std::printf("720p->4K tiles=%llu peak_payload=%llu bytes\n",(unsigned long long)rr.tiles,(unsigned long long)rr.peak_tile_bytes);
 req.source={3840,2160};req.target={1280,720};rr=render(make_plan(req),up,down);
 CHECK(rr.ok()&&down.size()==rgba_bytes(req.target));
 std::printf("4K->720p tiles=%llu peak_payload=%llu bytes\n",(unsigned long long)rr.tiles,(unsigned long long)rr.peak_tile_bytes);
 // Abort leaves last committed output unchanged, even after writing a tile.
 req.source={8,8};req.target={16,16};req.tile_edge=4;
 src=pattern(req.source);Bytes previous{1,2,3},visible=previous;
 CHECK(render(make_plan(req),src,visible,1).error==ResolveError::Write&&visible==previous);
 CHECK(render(make_plan(req),src,visible,-1,true).error==ResolveError::Cancelled&&visible==previous);
 auto invalid=req;invalid.target={32769,1};CHECK(!make_plan(invalid).ok());
 invalid=req;invalid.available_bytes=1;CHECK(make_plan(invalid).error==ResolveError::Memory);
 invalid=req;invalid.fps={0,1};CHECK(!make_plan(invalid).ok());
 invalid=req;invalid.processing=Processing::AI;CHECK(make_plan(invalid).error==ResolveError::ProviderUnavailable);
 invalid.allow_native_fallback=true;CHECK(make_plan(invalid).ok()&&make_plan(invalid).native_fallback);
 // Public planner routing metadata only, not inference or studio execution.
 for(unsigned c=0;c<9;++c)for(unsigned m=0;m<3;++m){
  req.consumer=static_cast<Consumer>(c);req.intelligence=static_cast<Intelligence>(m);
  CHECK(make_plan(req).ok());
 }
 std::printf("unified_resolution_test: %u checks, %u failures\n",checks,failed);
 return failed?1:0;
}
