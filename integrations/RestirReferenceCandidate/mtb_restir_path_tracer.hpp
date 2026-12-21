#pragma once
// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
#include "mtb_restir_mis.hpp"
#include <array>
#include <cstddef>
#include <new>
#include <stdexcept>
#include <vector>

namespace mtb::lsr::restir {
struct EmissiveTriangle { std::uint32_t triangle=0; Vec3 emission{}; };
struct Pixel {
 Surface surface{};
 DiReservoir initial{}, di{};
 GiReservoir gi_initial{}, gi{}; // immutable fresh proposal and selected GI output
 Vec3 direct{}, indirect{}, emission{}, hdr{};
};
struct FrameBuffers {
 unsigned width=0,height=0;
 std::vector<Pixel> current, previous;
 bool valid_history=false;
 std::uint64_t revision=0, last_frame=0;
 static std::uint64_t required_bytes(unsigned w,unsigned h) noexcept {
  if(!w||!h||w>16384||h>16384) return 0;
  return static_cast<std::uint64_t>(w)*h*2u*sizeof(Pixel);
 }
 // Caller must already reserve this incremental allocation through shared UMA,
 // INCLUDING overlap with the old buffers. This is not an independent ledger.
 bool resize(unsigned w,unsigned h,std::uint64_t admitted_bytes) {
  const auto bytes=required_bytes(w,h);
  if(!bytes||bytes>admitted_bytes||bytes>(std::numeric_limits<std::size_t>::max)()) return false;
  try {
   const auto n=static_cast<std::size_t>(w)*h;
   std::vector<Pixel> a(n),b(n);
   current.swap(a); previous.swap(b);
   width=w; height=h; valid_history=false;
   return true;
  } catch(const std::bad_alloc&) { return false; }
    catch(const std::length_error&) { return false; }
 }
};
struct Config {
 std::uint64_t seed=0,frame=0,scene_revision=0;
 unsigned candidates=4, history_cap=24, spatial_samples=4, radius_px=2;
 double reproject_distance=0.5, eps=1e-4;
 bool temporal=true, gi=true, reverse=false;
 bool gi_reuse=false; // opt-in common-support experiment, fresh inputs only
};
inline std::uint64_t mix_seed(std::uint64_t v) noexcept {
 v=(v^(v>>30u))*0xbf58476d1ce4e5b9ULL;
 v=(v^(v>>27u))*0x94d049bb133111ebULL;
 return v^(v>>31u);
}
inline Pcg32 pixel_rng(std::uint64_t seed,std::uint64_t frame,std::size_t pixel,
                       std::uint64_t pass) noexcept {
 return Pcg32(mix_seed(seed+0x9e3779b97f4a7c15ULL)^
              mix_seed(frame+0x243f6a8885a308d3ULL)^
              mix_seed(static_cast<std::uint64_t>(pixel)+0x13198a2e03707344ULL),
              mix_seed(seed)^pass);
}
inline bool valid_lights(const Bvh& bvh,std::span<const EmissiveTriangle> lights) {
 if(lights.size()>(std::numeric_limits<std::uint32_t>::max)()) return false;
 const auto& tris=bvh.triangles();
 for(std::size_t i=0;i<lights.size();++i) {
  const auto& l=lights[i];
  if(l.triangle>=tris.size()||!nonnegative(l.emission)||!positive(triangle_area(tris[l.triangle]))) return false;
  for(std::size_t j=0;j<i;++j) if(lights[j].triangle==l.triangle) return false;
 }
 return true;
}
inline Vec3 light_emission(std::span<const EmissiveTriangle> lights,std::uint32_t tri) {
 for(const auto& l:lights) if(l.triangle==tri) return l.emission;
 return {};
}
inline Surface surface_from_hit(const Bvh& bvh,const Ray& ray,const TriHit& hit) {
 const auto& t=bvh.triangles()[hit.triangle];
 const Vec3 n=cross(t.v1-t.v0,t.v2-t.v0);
 const double len=std::sqrt(dot(n,n));
 if(!positive(len)) return {};
 const auto p=ray.origin+ray.direction*hit.t;
 return {p,n/len,{0.8,0.8,0.8},all_finite(p)};
}
inline DiReservoir initial_di(const Bvh& bvh,std::span<const EmissiveTriangle> lights,
                             const Surface& x,unsigned candidates,Pcg32& rng) {
 DiReservoir r{};
 if(lights.empty()||!x.valid) return r;
 for(unsigned j=0;j<candidates;++j) {
  const auto& l=lights[rng.bounded(static_cast<std::uint32_t>(lights.size()))];
  const auto& t=bvh.triangles()[l.triangle];
  const double a=triangle_area(t);
  const double u=std::sqrt(rng.uniform()),v=rng.uniform();
  const DiSample s{t.v0*(1-u)+t.v1*(u*(1-v))+t.v2*(u*v),
                   unit(cross(t.v1-t.v0,t.v2-t.v0)),l.emission,
                   1.0/(static_cast<double>(lights.size())*a)};
  const double p=target(x,s);
  if(!positive(s.area_pdf)||!r.add(s,p,p/s.area_pdf,1,rng)) return {};
 }
 r.finalize(candidates);
 return r;
}
inline bool compatible(const Surface& a,const Surface& b,double distance) {
 const auto d=a.position-b.position;
 return a.valid&&b.valid&&dot(a.normal,b.normal)>=0.75&&dot(d,d)<=distance*distance;
}
inline void sample_gi(Pixel& pixel,const Bvh& bvh,std::span<const EmissiveTriangle> lights,
                      const Config& cfg,Pcg32& rng) {
 const auto& x=pixel.surface;
 // A missed or zero-contribution path is still one draw.
 const auto zero=[&] { pixel.gi_initial={}; (void)pixel.gi_initial.add({},0,0,1,rng); };
 const auto a=rng.uniform(), b=rng.uniform(), r=std::sqrt(a);
 const double phi=2*kPi*b;
 const Vec3 wi=Frame(x.normal).to_world({r*std::cos(phi),r*std::sin(phi),std::sqrt(1-a)});
 const Ray ray{x.position,wi};
 TriHit hit{};
 if(!bvh.nearest(ray,cfg.eps,1e30,hit)) { zero(); return; }
 const auto secondary=surface_from_hit(bvh,ray,hit);
 // Primary light hits already belong to DI, so exclude emissive term here.
 // Still evaluate reflected NEE at the secondary surface if front-facing.
 if(!secondary.valid||dot(secondary.normal,wi*-1)<=0) { zero(); return; }
 const auto d=initial_di(bvh,lights,secondary,cfg.candidates,rng);
 const auto outgoing=shade_di(secondary,d,bvh,cfg.eps);
 const double pdf=(std::max)(0.0,dot(x.normal,wi))/kPi;
 GiSample s{secondary.position,secondary.normal,outgoing,0};
 s.area_pdf=gi_area_pdf(x,s,pdf);
 if(!positive(s.area_pdf)) { zero(); return; }
 const double p=gi_target(x,s);
 if(!pixel.gi_initial.add(s,p,p/s.area_pdf,1,rng)) { zero(); return; }
 pixel.gi_initial.finalize(1);
}
template<class Camera,class Project>
bool trace_restir_frame(FrameBuffers& fb,const Bvh& bvh,std::span<const EmissiveTriangle> lights,
                        const Camera& camera,const Project& project,const Config& cfg) {
 const auto n=static_cast<std::size_t>(fb.width)*fb.height;
 if(!FrameBuffers::required_bytes(fb.width,fb.height)||fb.current.size()!=n||fb.previous.size()!=n||
    !valid_lights(bvh,lights)||!cfg.candidates||cfg.candidates>64||!cfg.history_cap||
    cfg.history_cap>65535||cfg.spatial_samples>16||cfg.radius_px>128||
    !positive(cfg.eps)||!std::isfinite(cfg.reproject_distance)||cfg.reproject_distance<0) return false;
 const bool history=fb.valid_history&&cfg.temporal&&fb.revision==cfg.scene_revision&&
   cfg.frame>0&&fb.last_frame==cfg.frame-1;
 for(std::size_t i=0;i<n;++i) {
  auto& p=fb.current[i]; p={};
  const auto x=static_cast<unsigned>(i%fb.width),y=static_cast<unsigned>(i/fb.width);
  const Ray ray=camera(x,y,fb.width,fb.height);
  if(!all_finite(ray.origin)||!all_finite(ray.direction)||!positive(dot(ray.direction,ray.direction))) continue;
  TriHit hit{};
  if(!bvh.nearest(ray,cfg.eps,1e30,hit)) continue;
  p.surface=surface_from_hit(bvh,ray,hit);
  if(!p.surface.valid||dot(p.surface.normal,ray.direction)>=0) { p.surface.valid=false; continue; }
  p.emission=light_emission(lights,hit.triangle);
  auto rng=pixel_rng(cfg.seed,cfg.frame,i,1);
  p.initial=initial_di(bvh,lights,p.surface,cfg.candidates,rng);
  if(cfg.gi) sample_gi(p,bvh,lights,cfg,rng);
 }
 for(std::size_t order=0;order<n;++order) {
  const auto i=cfg.reverse?n-1-order:order;
  auto& p=fb.current[i];
  if(!p.surface.valid) continue;
  auto rng=pixel_rng(cfg.seed,cfg.frame,i,2);
  p.di=p.initial;
  p.gi=p.gi_initial;
  auto gi_rng=pixel_rng(cfg.seed,cfg.frame,i,3);
  if(history) {
   double u=0,v=0;
   if(project(p.surface.position,u,v)&&std::isfinite(u)&&std::isfinite(v)&&u>=0&&u<1&&v>=0&&v<1) {
    const auto x=static_cast<unsigned>(u*fb.width),y=static_cast<unsigned>(v*fb.height);
    if(x<fb.width&&y<fb.height) {
     const auto& prev=fb.previous[static_cast<std::size_t>(y)*fb.width+x];
     if(compatible(p.surface,prev.surface,cfg.reproject_distance)&&
        !reuse(p.di,prev.di,p.surface,cfg.history_cap,rng)) return false;
     if(cfg.gi&&cfg.gi_reuse&&compatible(p.surface,prev.surface,cfg.reproject_distance)&&
        !reuse_gi_fresh(p.gi,prev.gi_initial,p.surface,gi_rng)) return false;
    }
   }
  }
  std::array<std::size_t,16> used{};
  unsigned count=0;
  const int x=static_cast<int>(i%fb.width),y=static_cast<int>(i/fb.width);
  const auto side=2u*cfg.radius_px+1u;
  for(unsigned j=0;j<cfg.spatial_samples;++j) {
   const int sx=x+static_cast<int>(rng.bounded(side))-static_cast<int>(cfg.radius_px);
   const int sy=y+static_cast<int>(rng.bounded(side))-static_cast<int>(cfg.radius_px);
   if(sx<0||sy<0||sx>=static_cast<int>(fb.width)||sy>=static_cast<int>(fb.height)) continue;
   const auto idx=static_cast<std::size_t>(sy)*fb.width+static_cast<std::size_t>(sx);
   if(idx==i||std::find(used.begin(),used.begin()+count,idx)!=used.begin()+count) continue;
   used[count++]=idx;
   const auto& q=fb.current[idx];
   if(compatible(p.surface,q.surface,cfg.reproject_distance)&&
      !reuse(p.di,q.initial,p.surface,cfg.history_cap,rng)) return false;
   if(cfg.gi&&cfg.gi_reuse&&compatible(p.surface,q.surface,cfg.reproject_distance)&&
      !reuse_gi_fresh(p.gi,q.gi_initial,p.surface,gi_rng)) return false;
  }
  p.di.finalize(cfg.history_cap);
  p.direct=shade_di(p.surface,p.di,bvh,cfg.eps);
  p.gi.finalize(cfg.history_cap);
  p.indirect=shade_gi(p.surface,p.gi,bvh,cfg.eps);
  p.hdr=p.direct+p.indirect+p.emission;
  if(!nonnegative(p.hdr)) return false;
 }
 fb.current.swap(fb.previous);
 fb.valid_history=true; fb.revision=cfg.scene_revision; fb.last_frame=cfg.frame;
 return true;
}
} // namespace mtb::lsr::restir
