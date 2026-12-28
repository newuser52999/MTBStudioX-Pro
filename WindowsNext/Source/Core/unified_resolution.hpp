#pragma once
// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
#include "resample_lattice.hpp"
#include "preview_pacing.hpp"
#include <array>
#include <functional>
namespace mtb::upscale {
struct Preset {const char* label;Extent size;};
inline constexpr std::array<Preset,15> resolution_presets{{
 {"240p",{426,240}},{"360p",{640,360}},{"480p",{854,480}},{"720p",{1280,720}},
 {"1080p",{1920,1080}},{"1440p",{2560,1440}},{"4K",{3840,2160}},{"8K",{7680,4320}},
 {"12K",{11520,6480}},{"16K",{15360,8640}},{"20K",{19200,10800}},{"24K",{23040,12960}},
 {"28K",{26880,15120}},{"32K",{30720,17280}},{"custom",{0,0}}
}};
// Callers are routing labels, not extra copies of the engine.
enum class Consumer {Game,Asset3D,Animation,Movie,Simulation,App,Web,ReCreate,ReEdit};
enum class Intelligence {Local,Online,Mixed};
enum class Processing {Native,AI,Hybrid,Automatic};
enum class ResolveError {None,Invalid,Memory,ProviderUnavailable,Read,Write,Cancelled,Math};
struct RequestPlan {
 Extent source{},target{};
 Consumer consumer=Consumer::Game;
 Intelligence intelligence=Intelligence::Local;
 Processing processing=Processing::Native;
 PresentationRate fps{30,1};
 // Tile working budget only; caller deducts resident scene/model/backend use.
 std::uint64_t available_bytes=64ull*1024*1024;
 unsigned tile_edge=256;
 bool alpha_weight=true,allow_native_fallback=false;
};
struct ResolutionPlan {
 RequestPlan request{};
 unsigned tile_w=0,tile_h=0;
 std::uint64_t max_tile_bytes=0;
 ResolveError error=ResolveError::Invalid;
 bool native_fallback=false;
 bool ok()const{return error==ResolveError::None;}
};
inline bool valid_request(const RequestPlan& r){
 return valid_extent(r.source)&&valid_extent(r.target)&&r.fps.valid()&&r.tile_edge&&
 static_cast<unsigned>(r.consumer)<=static_cast<unsigned>(Consumer::ReEdit)&&
 static_cast<unsigned>(r.intelligence)<=static_cast<unsigned>(Intelligence::Mixed)&&
 static_cast<unsigned>(r.processing)<=static_cast<unsigned>(Processing::Automatic);
}
// Conservative worst tile footprint including both interpolation neighbors;
// area overlap can extend one pixel beyond a ceil-ratio footprint.
inline unsigned worst_axis(unsigned src,unsigned dst,unsigned tile){
 const auto bound=(std::uint64_t(src)*tile+dst-1)/dst+2;
 return static_cast<unsigned>((std::min)(std::uint64_t(src),bound));
}
inline std::uint64_t worst_bytes(const RequestPlan& r,unsigned w,unsigned h){
 return rgba_bytes({worst_axis(r.source.w,r.target.w,w),worst_axis(r.source.h,r.target.h,h)})+
        rgba_bytes({w,h});
}
inline ResolutionPlan make_plan(const RequestPlan& r){
 ResolutionPlan p;p.request=r;
 if(!valid_request(r))return p;
 // AI inference/temporal reconstruction requires a separately qualified
 // adapter; do not silently label mathematical output as AI-enhanced.
 if(r.processing==Processing::AI||r.processing==Processing::Hybrid){
  if(!r.allow_native_fallback){p.error=ResolveError::ProviderUnavailable;return p;}
  p.native_fallback=true;
 }
 p.tile_w=(std::min)({r.tile_edge,r.target.w,master_axis_limit});
 p.tile_h=(std::min)({r.tile_edge,r.target.h,master_axis_limit});
 for(;;){
  p.max_tile_bytes=worst_bytes(r,p.tile_w,p.tile_h);
  if(p.max_tile_bytes<=r.available_bytes){p.error=ResolveError::None;return p;}
  if(p.tile_w==1&&p.tile_h==1){p.error=ResolveError::Memory;return p;}
  if(p.tile_w>=p.tile_h&&p.tile_w>1)p.tile_w=(p.tile_w+1)/2;
  else p.tile_h=(p.tile_h+1)/2;
 }
}
inline bool valid_plan(const ResolutionPlan& p){
 return p.ok()&&valid_request(p.request)&&p.tile_w&&p.tile_h&&
 p.tile_w<=p.request.target.w&&p.tile_h<=p.request.target.h&&
 p.max_tile_bytes==worst_bytes(p.request,p.tile_w,p.tile_h)&&
 p.max_tile_bytes<=p.request.available_bytes&&
 (!(p.request.processing==Processing::AI||p.request.processing==Processing::Hybrid)||
  (p.request.allow_native_fallback&&p.native_fallback));
}
template<class F> bool each_tile(const ResolutionPlan& p,F&& func){
 if(!valid_plan(p))return false;
 const auto d=p.request.target;
 for(unsigned y=0;y<d.h;y+=p.tile_h)for(unsigned x=0;x<d.w;x+=p.tile_w){
  Region out{x,y,(std::min)(p.tile_w,d.w-x),(std::min)(p.tile_h,d.h-y)};
  if(!func(needed_region(p.request.source,d,out),out))return false;
 }
 return true;
}
// Source and sink own external storage. Sink must stage privately until
// commit(); abort() discards the stage. No arbitrary path, AI weights or
// network operation is performed here. Cancellation is checked per tile.
using RegionReader=std::function<bool(Region,std::uint8_t*,std::size_t)>;
struct RegionSink {
 std::function<bool(Extent)> begin;
 std::function<bool(Region,const std::uint8_t*,std::size_t)> write;
 std::function<bool()> commit;
 std::function<void()> abort;
};
struct ResolutionReceipt {
 ResolveError error=ResolveError::Invalid;
 std::uint64_t tiles=0,peak_tile_bytes=0;
 bool native_fallback=false;
 bool ok()const{return error==ResolveError::None;}
};
inline ResolutionReceipt execute_tiles(const ResolutionPlan& p,const RegionReader& read,const RegionSink& sink,
 const std::function<bool()>& cancelled={}){
 ResolutionReceipt r;r.native_fallback=p.native_fallback;
 if(!valid_plan(p)||!read||!sink.begin||!sink.write||!sink.commit||!sink.abort)return r;
 bool started=false;
 const auto abort=[&]{if(started)try{sink.abort();}catch(...){}};
 try{
  started=true;
  if(!sink.begin(p.request.target)){r.error=ResolveError::Write;abort();return r;}
  const bool finished=each_tile(p,[&](Region in,Region out){
   if(cancelled&&cancelled()){r.error=ResolveError::Cancelled;return false;}
   const auto n=rgba_bytes({in.w,in.h}),m=rgba_bytes({out.w,out.h});
   if(!n||!m||n+m>p.max_tile_bytes){r.error=ResolveError::Memory;return false;}
   std::vector<std::uint8_t> src(static_cast<std::size_t>(n)),dst;
   if(!read(in,src.data(),src.size())){r.error=ResolveError::Read;return false;}
   if(!sample_region(p.request.source,p.request.target,in,out,src,dst,p.request.alpha_weight)){
    r.error=ResolveError::Memory;return false;
   }
   r.peak_tile_bytes=(std::max)(r.peak_tile_bytes,n+m);
   if(!sink.write(out,dst.data(),dst.size())){r.error=ResolveError::Write;return false;}
   ++r.tiles;return true;
  });
  if(!finished){abort();return r;}
  if(cancelled&&cancelled()){r.error=ResolveError::Cancelled;abort();return r;}
  if(!sink.commit()){r.error=ResolveError::Write;abort();return r;}
  started=false;r.error=ResolveError::None;return r;
 }catch(...){r.error=ResolveError::Memory;abort();return r;}
}
}
