#include "../Source/Core/lsr_path_reference.hpp"
#include <cmath>
#include <random>
#include <vector>
int main(){
 using namespace mtb::lsr;
 Material emitter;emitter.albedo={0,0,0};emitter.emission={2,3,4};
 std::vector<Sphere> scene{{{0,0,-3},1,emitter}};
 Ray camera{{0,0,0},{0,0,-1}};Hit h;
 if(!nearest_hit(camera,scene,0.0001,100,h)||std::abs(h.t-2)>1e-9)return 1;
 if(nearest_hit({{0,0,0},{0,1,0}},scene,0.0001,100,h))return 2;
 Rng rng(5);auto direct=trace(camera,scene,rng,5);
 if(direct.x!=2||direct.y!=3||direct.z!=4)return 3;
 if(!intersect(camera,scene[0],0.001,100,h)||h.normal.z!=1)return 4;
 std::vector<Sphere> empty;Rng r1(12),r2(12);
 auto a=trace(camera,empty,r1),b=trace(camera,empty,r2);
 if(a.x!=b.x||a.y!=b.y||a.z!=b.z||a.x!=0.03)return 5;
 auto c=pixel(8,8,16,16,scene,1234),d=pixel(8,8,16,16,scene,1234);
 if(c.x!=d.x||c.y!=d.y||c.z!=d.z)return 6;
 auto miss=intersect({{0,0,0},{0,0,0}},scene[0],0,100,h);
 if(miss)return 7;
 const Sphere s{{0,0,0},1,{}};
 if(!intersect({{-2,1,0},{1,0,0}},s,0,10,h)||std::abs(h.t-2)>1e-12)return 8;
 if(!intersect({{0,0,0},{2,0,0}},s,0,10,h)||std::abs(h.t-0.5)>1e-12)return 9;
 if(!intersect({{-3,0,0},{1,0,0}},s,3,10,h)||std::abs(h.t-4)>1e-12)return 10;
 const double nan=std::numeric_limits<double>::quiet_NaN();
 if(intersect({{nan,0,0},{1,0,0}},s,0,10,h))return 11;
 if(intersect({{-3,0,0},{nan,0,0}},s,0,10,h))return 12;
 if(intersect({{-3,0,0},{1,0,0}},s,nan,10,h))return 13;
 if(intersect({{-2,1.0001,0},{1,0,0}},s,0,10,h))return 14;
 // The coefficient c loses the radius and transverse offset at this distance.
 if(!intersect({{-1e8,0,0},{1,0,0}},s,0,2e8,h)||h.t!=99999999.0||h.normal.x!=-1)return 15;
 if(!intersect({{-1e8,1,0},{1,0,0}},s,0,2e8,h)||h.t!=1e8||h.normal.y!=1)return 16;
 if(intersect({{-1e8,1.0001,0},{1,0,0}},s,0,2e8,h))return 17;
 if(!intersect({{-1e8,0,0},{2,0,0}},s,5e7,1e8,h)||h.t!=50000000.5||h.normal.x!=1)return 18;
 if(!intersect({{0,-1e8,0.6},{0,1,0}},s,0,2e8,h)||std::abs(h.t-(1e8-0.8))>2e-8)return 19;
 const Sphere large{{0,0,0},2048,{}};
 if(!intersect({{-2048,10.24,0},{0.03125,0,0}},large,0,200000,h)||std::abs(h.t-0.8192051200640009)>1e-13)return 20;
 // Independent axis-aligned analytic reference; not a universal error bound.
 std::mt19937_64 random(26);
 for(unsigned i=0;i<100000;++i){
  const double radius=std::ldexp(1.0,int(random()%41)-20),speed=std::ldexp(1.0,int(random()%41)-20);
  const double distance=radius*std::ldexp(1.0,int(random()%27));
  const double factor=double(random()%2001)/1000.0,y=radius*factor;
  const Sphere sphere{{0,0,0},radius,{}};
  const bool found=intersect({{-distance,y,0},{speed,0,0}},sphere,0,3*distance/speed,h);
  if(found!=(factor<=1.0))return 21;
  if(found){
   const long double d0=distance,r=radius,yy=y,sp=speed;
   const long double expected=(((d0-r)*(d0+r)+yy*yy)/(d0+std::sqrt(r*r-yy*yy)))/sp;
   if(std::abs(static_cast<long double>(h.t)-expected)>1e-13L*(1+std::abs(expected)))return 22;
  }
 }
 // Normalization must preserve direction even when squaring over/underflows.
 const double inv_sqrt14=1/std::sqrt(14.0);
 const auto direction_ok=[&](Vec3 v){
  return std::abs(v.x-inv_sqrt14)<1e-15&&std::abs(v.y+2*inv_sqrt14)<1e-15&&std::abs(v.z-3*inv_sqrt14)<1e-15;
 };
 for(int e=-1074;e<=1021;++e){
  const double k=std::ldexp(1.0,e);
  if(!direction_ok(unit({k,-2*k,3*k})))return 23;
 }
 const double maximum=std::numeric_limits<double>::max();
 const auto diagonal=unit({maximum,maximum,maximum});
 if(std::abs(dot(diagonal,diagonal)-1)>1e-15||std::abs(diagonal.x-1/std::sqrt(3.0))>1e-15)return 24;
 for(const Vec3 invalid: {Vec3{},Vec3{nan,1,2},Vec3{1,std::numeric_limits<double>::infinity(),2}}){
  const auto fallback=unit(invalid);
  if(fallback.x!=0||fallback.y!=0||fallback.z!=1)return 25;
 }
 Rng extreme_rng(23);
 for(unsigned i=0;i<1000;++i){
  const auto sample=cosine_hemisphere({maximum,0,0},extreme_rng);
  if(!(sample.x>=0)||std::abs(dot(sample,sample)-1)>1e-14)return 26;
 }
 // Exact non-axis-aligned diameter: separating the midpoint and radius
 // avoids rounding the numerator before division at distant origins.
 const Sphere diagonal_sphere{{0,0,0},5,{}};
 const double distance=std::ldexp(1.0,49);
 const Ray diagonal_ray{{-3*distance,-4*distance,0},{3,4,0}};
 if(!intersect(diagonal_ray,diagonal_sphere,0,2*distance,h)||h.t!=distance-1||h.point.x!=-3||h.point.y!=-4)return 27;
 if(!intersect(diagonal_ray,diagonal_sphere,distance,2*distance,h)||h.t!=distance+1||h.point.x!=3||h.point.y!=4)return 28;
 // The roots are exactly representable but direction*t can round away
 // a half unit before the large origin cancels it. Fuse each coordinate.
 const double far_distance=std::ldexp(1.0,51);
 const Sphere small_diagonal{{0,0,0},2.5,{}};
 const Ray far_ray{{-3*far_distance,-4*far_distance,0},{3,4,0}};
 if(!intersect(far_ray,small_diagonal,0,2*far_distance,h)||h.t!=far_distance-0.5||h.point.x!=-1.5||h.point.y!=-2||std::abs(h.normal.x+0.6)>1e-15)return 29;
 if(!intersect(far_ray,small_diagonal,far_distance,2*far_distance,h)||h.t!=far_distance+0.5||h.point.x!=1.5||h.point.y!=2||std::abs(h.normal.x-0.6)>1e-15)return 30;
 // World coordinates can round back to the center; normals must remain local.
 for(int e=0;e<=1000;++e){
  const double translation=std::ldexp(1.0,e);
  const Sphere translated{{translation,-translation,translation},1,{}};
  if(!intersect({translated.center,{1,0,0}},translated,0,2,h)||h.t!=1||h.normal.x!=1||h.normal.y!=0||h.normal.z!=0)return 31;
  const Sphere diagonal_translated{translated.center,5,{}};
  if(!intersect({translated.center,{3,4,0}},diagonal_translated,0,2,h)||h.t!=1||std::abs(h.normal.x-0.6)>1e-15||std::abs(h.normal.y-0.8)>1e-15||h.normal.z!=0)return 32;
 }
 const double translated_x=std::ldexp(1.0,53);
 const Sphere offset_sphere{{translated_x,0,0},1,{}};
 const Ray offset_ray{{translated_x-8,0,0},{1,0,0}};
 if(!intersect(offset_ray,offset_sphere,0,10,h)||h.t!=7||h.normal.x!=-1)return 33;
 if(!intersect(offset_ray,offset_sphere,8,10,h)||h.t!=9||h.normal.x!=1)return 34;
 // An inexact origin-center subtraction retains the old world-space normal.
 const Sphere offset_small{{1,0,0},1,{}};
 const double remote=std::ldexp(1.0,54);
 if(!intersect({{-remote,0,0},{1,0,0}},offset_small,0,2*remote,h)||h.t!=remote||h.normal.x!=-1)return 35;
 // Power-of-two ray reparameterization must not change hit geometry.
 for(int e=-1022;e<=1021;++e){
  const double speed=std::ldexp(1.0,e),t=std::ldexp(1.0,-e);
  if(!intersect({{0,0,0},{speed,0,0}},s,0,maximum,h)||h.t!=t||h.point.x!=1||h.normal.x!=1)return 36;
  if(!intersect({{-2,0,0},{speed,0,0}},s,0,maximum,h)||h.t!=t||h.point.x!=-1||h.normal.x!=-1)return 37;
  if(!intersect({{-2,0,0},{speed,0,0}},s,std::nextafter(t,maximum),maximum,h)||h.t!=3*t||h.point.x!=1)return 38;
  if(!intersect({{0,0,0},{3*speed,4*speed,0}},diagonal_sphere,0,maximum,h)||h.t!=t||h.point.x!=3||h.point.y!=4||std::abs(h.normal.x-0.6)>1e-15)return 39;
  if(intersect({{0,2,0},{speed,0,0}},s,0,maximum,h))return 40;
  if(intersect({{0,0,0},{speed,0,0}},s,0,std::nextafter(t,0.0),h))return 41;
 }
 h.t=42;
 if(intersect({{0,0,0},{std::numeric_limits<double>::denorm_min(),0,0}},s,0,maximum,h)||h.t!=42)return 42;
 if(intersect({{0,0,0},{std::numeric_limits<double>::infinity(),0,0}},s,0,maximum,h)||h.t!=42)return 43;
 const Sphere tiny_sphere{{0,0,0},std::ldexp(1.0,-500),{}};
 const double huge_speed=std::ldexp(1.0,1023);
 if(intersect({{0,0,0},{huge_speed,0,0}},tiny_sphere,0,maximum,h)||h.t!=42)return 44;
 if(!intersect({{0,0,0},{huge_speed,0,0}},s,0,maximum,h)||h.t!=std::ldexp(1.0,-1023)||h.point.x!=1||h.normal.x!=1)return 45;
 if(!intersect({{1,0,0},{huge_speed,0,0}},s,0,maximum,h)||h.t!=0||h.normal.x!=1)return 46;
 // Individually normal squared magnitudes can still lose c or a*c when
 // the coefficient scale is dominated by an extreme ray direction.
 for(int e=-500;e<=500;++e){
  const double speed=std::ldexp(1.0,e),radius=std::ldexp(1.0,-e);
  const double t=std::ldexp(1.0,-2*e);
  const Sphere scaled_sphere{{0,0,0},radius,{}};
  if(!intersect({{0,0,0},{speed,0,0}},scaled_sphere,0,maximum,h)||h.t!=t||h.point.x!=radius||h.normal.x!=1)return 47;
  if(!intersect({{-2*radius,0,0},{speed,0,0}},scaled_sphere,0,maximum,h)||h.t!=t||h.point.x!=-radius||h.normal.x!=-1)return 48;
  if(intersect({{0,2*radius,0},{speed,0,0}},scaled_sphere,0,maximum,h))return 49;
 }
 for(int re=-500;re<=500;re+=25){
  for(int de=-500;de<=500;de+=25){
   const double radius=std::ldexp(1.0,re),speed=std::ldexp(1.0,de),t=std::ldexp(1.0,re-de);
   const Sphere scaled_sphere{{0,0,0},radius,{}};
   if(!intersect({{0,0,0},{speed,0,0}},scaled_sphere,0,maximum,h)||h.t!=t||h.point.x!=radius||h.normal.x!=1)return 50;
   if(!intersect({{-2*radius,0,0},{speed,0,0}},scaled_sphere,0,maximum,h)||h.t!=t||h.point.x!=-radius||h.normal.x!=-1)return 51;
   if(intersect({{0,2*radius,0},{speed,0,0}},scaled_sphere,0,maximum,h))return 52;
  }
 }
 // Scale sphere-local lengths before squaring at both ends of binary64.
 for(int e=-1074;e<=1022;++e){
  const double radius=std::ldexp(1.0,e);
  const Sphere extreme{{0,0,0},radius,{}};
  if(!intersect({{0,0,0},{radius,0,0}},extreme,0,4,h)||h.t!=1||h.point.x!=radius||h.normal.x!=1)return 53;
  if(!intersect({{-2*radius,0,0},{radius,0,0}},extreme,0,4,h)||h.t!=1||h.point.x!=-radius||h.normal.x!=-1)return 54;
  if(!intersect({{-2*radius,0,0},{radius,0,0}},extreme,2,4,h)||h.t!=3||h.point.x!=radius||h.normal.x!=1)return 55;
  if(intersect({{0,2*radius,0},{radius,0,0}},extreme,0,4,h))return 56;
  if(intersect({{0,0,0},{radius,0,0}},extreme,0,0.5,h))return 57;
 }
 // A finite ray parameter cannot authorize an infinite world hit point.
 // Reject an unrepresentable point without changing the caller's Hit.
 for(double sign: {-1.0,1.0}){
  for(int e=1018;e<=1023;++e){
   const double radius=std::ldexp(1.0,e);
   const Sphere edge{{sign*maximum,0,0},radius,{}};
   h={42,{1,2,3},{4,5,6},{{7,8,9},{10,11,12}}};
   if(intersect({edge.center,{sign,0,0}},edge,0,maximum,h))return 58;
   if(h.t!=42||h.point.x!=1||h.point.y!=2||h.point.z!=3||h.normal.x!=4||h.normal.y!=5||h.normal.z!=6||h.material.albedo.x!=7||h.material.albedo.y!=8||h.material.albedo.z!=9||h.material.emission.x!=10||h.material.emission.y!=11||h.material.emission.z!=12)return 59;
   if(!intersect({edge.center,{-sign,0,0}},edge,0,maximum,h)||h.t!=radius||h.point.x!=sign*(maximum-radius)||h.normal.x!=-sign)return 60;
  }
 }
 // Start on a sphere. The inward component is smaller than one ULP
 // of either opposing product. The positive exit is still representable.
 const Sphere grazing{{0,0,0},13,{}};
 for(int e=55;e<=1000;++e){
  const double inward=std::ldexp(1.0,-e);
  const double exit_t=(8.0*inward)/17.0;
  if(!intersect({{3,4,12},{4,-inward,-1}},grazing,exit_t/2,2*exit_t,h)
      ||std::abs(h.t-exit_t)>exit_t*1e-14)return 61;
  if(intersect({{3,4,12},{4,inward,-1}},grazing,exit_t/2,2*exit_t,h))return 62;
 }
 const double shift=std::ldexp(1.0,-27);
 if(cross({1+shift,1,0},{1,1-shift,0}).z!=-shift*shift)return 63;
 return 0;
}
