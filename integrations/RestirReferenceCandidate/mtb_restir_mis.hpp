#pragma once
// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Isolated CPU reference candidate. Uses the reconciled LSR geometry/BSDF.
#include "lsr_path_bvh.hpp"
#include "lsr_path_bsdf.hpp"
#include <bit>
#include <cstdint>
#include <limits>
#include <span>

namespace mtb::lsr::restir {
struct Pcg32 {
 std::uint64_t state=0, inc=1;
 explicit Pcg32(std::uint64_t seed, std::uint64_t seq=1) noexcept {
  inc=(seq<<1u)|1u; next(); state+=seed; next();
 }
 std::uint32_t next() noexcept {
  const auto old=state;
  state=old*6364136223846793005ULL+inc;
  return std::rotr(static_cast<std::uint32_t>(((old>>18u)^old)>>27u),
                   static_cast<int>(old>>59u));
 }
 double uniform() noexcept { return static_cast<double>(next())/4294967296.0; }
 std::uint32_t bounded(std::uint32_t n) noexcept {
  if (!n) return 0;
  const std::uint32_t threshold=(0u-n)%n;
  for (;;) { const auto v=next(); if(v>=threshold) return v%n; }
 }
};
inline bool positive(double v) noexcept { return std::isfinite(v)&&v>0; }
inline bool nonnegative(Vec3 v) noexcept { return all_finite(v)&&v.x>=0&&v.y>=0&&v.z>=0; }
inline double balance(double a,double b) noexcept {
 if(!positive(a)||!std::isfinite(b)||b<0) return 0;
 const auto m=(std::max)(a,b); return (a/m)/(a/m+b/m);
}
// Reuse existing power heuristic after normalizing PDFs to avoid square overflow.
inline double power(double a,double b) noexcept {
 if(!positive(a)||!std::isfinite(b)||b<0) return 0;
 const auto m=(std::max)(a,b);
 return mtb::lsr::power_heuristic(1,a/m,1,b/m);
}
// Area -> solid angle; caller must compare in the same measure.
inline double area_to_solid_angle(double p_area,double d2,double light_cos) noexcept {
 if(!positive(p_area)||!positive(d2)||!positive(light_cos)||light_cos>1) return 0;
 const double p=(p_area/light_cos)*d2;
 return positive(p)?p:0;
}
struct Surface { Vec3 position{}, normal{}, albedo{0.8,0.8,0.8}; bool valid=false; };
struct DiSample { Vec3 position{}, normal{}, emission{}; double area_pdf=0; };
struct GiSample { Vec3 hit_pos{}, hit_normal{}, outgoing{}; double area_pdf=0; }; // area density at the secondary vertex
template<class Sample> struct Reservoir {
 Sample sample{};
 double sum=0, W=0, target=0;
 std::uint32_t M=0;
 bool selected=false;
 // Invalid proposal rejected atomically; zero target is a valid zero-weight draw.
 bool add(const Sample& s,double p,double weight,std::uint32_t count,Pcg32& rng) noexcept {
  if(!count||!std::isfinite(p)||p<0||!std::isfinite(weight)||weight<0||
     (p==0&&weight!=0)||(p>0&&weight==0)||
     count>(std::numeric_limits<std::uint32_t>::max)()-M||
     !std::isfinite(sum+weight)) return false;
  M+=count; sum+=weight; W=0;
  if(weight>0 && (!selected||rng.uniform()<weight/sum)) {
   sample=s; target=p; selected=true;
  }
  return true;
 }
 void finalize(std::uint32_t cap) noexcept {
  if(!cap) { *this={}; return; }
  if(M>cap) {
   sum*=static_cast<double>(cap)/static_cast<double>(M);
   M=cap;
  }
  W=selected&&M&&positive(target)?(sum/static_cast<double>(M))/target:0;
  if(!std::isfinite(W)) { *this={}; }
 }
};
using DiReservoir=Reservoir<DiSample>;
using GiReservoir=Reservoir<GiSample>;
inline double triangle_area(const Triangle& t) noexcept {
 const Vec3 c=cross(t.v1-t.v0,t.v2-t.v0);
 return 0.5*std::sqrt(dot(c,c));
}
inline bool segment_visible(const Bvh& bvh,Vec3 a,Vec3 b,double eps) noexcept {
 const auto d=b-a; const double d2=dot(d,d);
 if(!positive(eps)||!positive(d2)) return false;
 const double dist=std::sqrt(d2);
 return dist>2*eps&&!bvh.occluded({a,d/dist},eps,dist-eps);
}
// Physical area-measure unoccluded integrand. Visibility is applied once at shading.
inline Vec3 direct_integrand(const Surface& x,const DiSample& s) noexcept {
 if(!x.valid||!nonnegative(x.albedo)||!nonnegative(s.emission)) return {};
 const Vec3 d=s.position-x.position;
 const double d2=dot(d,d);
 if(!positive(d2)) return {};
 const Vec3 wi=d/std::sqrt(d2);
 const double cr=(std::max)(0.0,dot(x.normal,wi));
 const double cl=(std::max)(0.0,dot(s.normal,wi*-1));
 const auto f=x.albedo.mul(s.emission)*(cr*cl/(kPi*d2));
 return nonnegative(f)?f:Vec3{};
}
inline double target(const Surface& x,const DiSample& s) noexcept {
 return luminance(direct_integrand(x,s));
}
inline Vec3 shade_di(const Surface& x,const DiReservoir& r,const Bvh& bvh,double eps) noexcept {
 if(!r.selected||!positive(r.W)||!segment_visible(bvh,x.position,r.sample.position,eps)) return {};
 const auto c=direct_integrand(x,r.sample)*r.W;
 return nonnegative(c)?c:Vec3{};
}
// Basic reservoir reuse, not pairwise MIS. Source/destination support changes
// and correlated repeated reuse can bias this mode; fresh RIS is the reference.
inline bool reuse(DiReservoir& dst,const DiReservoir& src,const Surface& x,
                  std::uint32_t cap,Pcg32& rng) noexcept {
 const auto m=(std::min)(src.M,cap);
 if(!m) return true;
 const double p=src.selected?target(x,src.sample):0;
 const double w=(src.selected?p*src.W*static_cast<double>(m):0);
 if(p>0&&!positive(w)) return false;
 return dst.add(src.sample,p,w,m,rng);
}
// Differential solid angle per unit area on the secondary surface.
// p_A(y | x) = p_omega(wi | x) * abs(n_y . -wi) / |y-x|^2.
// One-sided Lambertian paths only; a shared secondary area measure absorbs
// the reconnection Jacobian, so reuse must NOT multiply another Jacobian.
inline double gi_area_scale(const Surface& x,const GiSample& s) noexcept {
 if(!x.valid||!all_finite(x.position)||!all_finite(s.hit_pos)||!all_finite(s.hit_normal)) return 0;
 const Vec3 d=s.hit_pos-x.position;
 const double d2=dot(d,d);
 if(!positive(d2)) return 0;
 const double c=dot(s.hit_normal,d*(-1/std::sqrt(d2)));
 if(!positive(c)) return 0;
 const double a=(std::min)(c,1.0)/d2;
 return positive(a)?a:0;
}
inline double gi_area_pdf(const Surface& x,const GiSample& s,double p_omega) noexcept {
 if(!positive(p_omega)) return 0;
 const auto p=p_omega*gi_area_scale(x,s);
 return positive(p)?p:0;
}
inline Vec3 gi_integrand(const Surface& x,const GiSample& s) noexcept {
 // The same Lambertian geometry kernel as DI; outgoing is reflected
 // secondary radiance without the direct emission term.
 return direct_integrand(x,{s.hit_pos,s.hit_normal,s.outgoing,s.area_pdf});
}
inline double gi_target(const Surface& x,const GiSample& s) noexcept {
 return luminance(gi_integrand(x,s));
}
inline Vec3 shade_gi(const Surface& x,const GiReservoir& r,const Bvh& bvh,double eps) noexcept {
 if(!r.selected||!positive(r.W)||!segment_visible(bvh,x.position,r.sample.hit_pos,eps)) return {};
 const auto c=gi_integrand(x,r.sample)*r.W;
 return nonnegative(c)?c:Vec3{};
}
// Only fresh source draws (M=1, including misses) are pooled. No recursively
// reused reservoirs, and no claim for sources with different path support.
inline bool reuse_gi_fresh(GiReservoir& dst,const GiReservoir& src,const Surface& x,
                           Pcg32& rng) noexcept {
 if(!src.M) return true;
 if(src.M!=1) return false;
 const auto p=src.selected?gi_target(x,src.sample):0;
 const auto w=src.selected?p*src.W:0;
 if(p>0&&!positive(w)) return false;
 return dst.add(src.sample,p,w,1,rng);
}
} // namespace mtb::lsr::restir
