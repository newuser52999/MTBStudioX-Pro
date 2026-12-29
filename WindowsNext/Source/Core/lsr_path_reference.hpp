#pragma once
// MTB LSR original CPU reference path tracer. No external source code.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
#include "../../../integrations/math/MC1000/mc1000_core.hpp"
namespace mtb::lsr {
struct Vec3 {
 double x=0,y=0,z=0;
 Vec3 operator+(Vec3 b)const{return {x+b.x,y+b.y,z+b.z};}
 Vec3 operator-(Vec3 b)const{return {x-b.x,y-b.y,z-b.z};}
 Vec3 operator*(double s)const{return {x*s,y*s,z*s};}
 Vec3 operator/(double s)const{return {x/s,y/s,z/s};}
 Vec3 mul(Vec3 b)const{return {x*b.x,y*b.y,z*b.z};}
};
inline double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec3 cross(Vec3 a,Vec3 b){
 using math::mc1000::hm_aml::difference_of_products;
 return {difference_of_products(a.y,b.z,a.z,b.y),difference_of_products(a.z,b.x,a.x,b.z),
         difference_of_products(a.x,b.y,a.y,b.x)};
}
inline Vec3 unit(Vec3 v){
 // Scale before squaring, including subnormal inputs and vectors whose
 // Euclidean length is larger than the largest representable double.
 if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return {0,0,1};
 const double scale=(std::max)({std::abs(v.x),std::abs(v.y),std::abs(v.z)});
 if(!(scale>0))return {0,0,1};
 const Vec3 scaled=v/scale;
 return scaled/std::sqrt(dot(scaled,scaled));
}
struct Ray{Vec3 origin,direction;};
struct Material{Vec3 albedo{0.8,0.8,0.8};Vec3 emission{};};
struct Sphere{Vec3 center;double radius=1;Material material;};
struct Hit {double t=0;Vec3 point,normal;Material material;};
inline bool intersect(const Ray& ray,const Sphere& sphere,double near_t,double far_t,Hit& hit){
 if(!(sphere.radius>0)||!std::isfinite(sphere.radius)||!(far_t>near_t))return false;
 const Vec3 original_oc=ray.origin-sphere.center;
 Vec3 oc=original_oc;
 double radius=sphere.radius;
 // Keep squared spatial quantities representable when the whole local
 // geometry is extremely small or large. Preserve the original ray units.
 const double spatial_max=(std::max)({std::abs(oc.x),std::abs(oc.y),std::abs(oc.z),radius});
 if(!std::isfinite(spatial_max))return false;
 int spatial_exponent=0;
 if(spatial_max<std::ldexp(1.0,-500)||spatial_max>std::ldexp(1.0,500)){
  std::frexp(spatial_max,&spatial_exponent);
  oc={std::scalbn(oc.x,-spatial_exponent),std::scalbn(oc.y,-spatial_exponent),std::scalbn(oc.z,-spatial_exponent)};
  radius=std::scalbn(radius,-spatial_exponent);
  if(!(radius>0))return false;
 }
 // Binary normalization before forming coefficients avoids losing a small
 // sphere term even when the direction's squared magnitude is normal.
 Vec3 direction=ray.direction;
 if(!std::isfinite(direction.x)||!std::isfinite(direction.y)||!std::isfinite(direction.z))return false;
 const double magnitude=(std::max)({std::abs(direction.x),std::abs(direction.y),std::abs(direction.z)});
 if(!(magnitude>0))return false;
 int direction_exponent=0;
 std::frexp(magnitude,&direction_exponent);
 direction={std::scalbn(direction.x,-direction_exponent),std::scalbn(direction.y,-direction_exponent),std::scalbn(direction.z,-direction_exponent)};
 double a=dot(direction,direction);
 // A grazing ray can cancel along two axes. Retain its inward component.
 double b=math::mc1000::hm_aml::dot3({oc.x,oc.y,oc.z},{direction.x,direction.y,direction.z});
 // Factor the largest coordinate's difference of squares before summing
 // the remaining squares, preserving small offsets near the sphere surface.
 Vec3 absolute{std::abs(oc.x),std::abs(oc.y),std::abs(oc.z)};
 if(absolute.y>absolute.x)std::swap(absolute.x,absolute.y);
 if(absolute.z>absolute.x)std::swap(absolute.x,absolute.z);
 double c=std::fma(absolute.y,absolute.y,std::fma(absolute.z,absolute.z,(absolute.x-radius)*(absolute.x+radius)));
 if(!(a>0)||!std::isfinite(a)||!std::isfinite(b)||!std::isfinite(c))return false;
 const double scale=(std::max)({a,std::abs(b),std::abs(c)});
 int exponent=0;std::frexp(scale,&exponent);
 a=std::scalbn(a,-exponent);b=std::scalbn(b,-exponent);c=std::scalbn(c,-exponent);
 if(!(a>0))return false;
 const double ac=a*c;
 double discriminant=math::mc1000::hm_aml::difference_of_products(b,b,a,c);
 // A compensated coefficient discriminant cannot recover radius information
 // already rounded out of c. Near cancellation, use the geometric identity
 // b*b-a*c = a*r*r - |oc cross direction|^2 in the same binary scale.
 if(c!=0.0 && std::abs(discriminant)<=0.125*((std::max)(b*b,std::abs(ac)))){
  const int half=exponent/2;
  const auto scaled=[](Vec3 v,int e){return Vec3{std::scalbn(v.x,e),std::scalbn(v.y,e),std::scalbn(v.z,e)};};
  const Vec3 o=scaled(oc,-half),d=scaled(direction,half-exponent);
  const Vec3 perpendicular=cross(o,d);
  const double scaled_radius=std::scalbn(radius,-half);
  const double radius_squared=std::scalbn(scaled_radius*scaled_radius,2*half-exponent);
  const double perpendicular_squared=dot(perpendicular,perpendicular);
  discriminant=std::fma(a,radius_squared,-perpendicular_squared);
 }
 if(!(discriminant>=0)||!std::isfinite(discriminant))return false;
 // On the surface, the polynomial factors as t*(a*t+2*b). Squaring
 // the tiny inward projection can underflow even when both roots fit.
 const double sd=c==0.0?std::abs(b):std::sqrt(discriminant);
 const double q=-b-std::copysign(sd,b);
 // When the roots are close, direct subtraction is well conditioned; c/q
 // would reintroduce the rounded coefficient that lost the sphere radius.
 double t0,t1;
 if(sd<=0.5*std::abs(b)){const double center=-b/a,delta=sd/a;t0=center-delta;t1=center+delta;}
 else{t0=q==0?-b/a:q/a;t1=q==0?t0:c/q;}
 if(t1<t0)std::swap(t0,t1);
 if(spatial_exponent!=direction_exponent){
  const auto original_t=[&](double root){
   const double t=std::scalbn(root,spatial_exponent-direction_exponent);
   // A nonzero root that cannot even be represented as a nonzero double
   // is not a valid zero-distance intersection.
   return t==0&&root!=0?std::numeric_limits<double>::quiet_NaN():t;
  };
  t0=original_t(t0);t1=original_t(t1);
 }
 const auto valid=[&](double t){return std::isfinite(t)&&t>=near_t&&t<=far_t;};
 double t=valid(t0)?t0:t1;
 if(!valid(t))return false;
 // Avoid rounding the product before cancellation against a distant origin.
 const Vec3 point{std::fma(ray.direction.x,t,ray.origin.x),std::fma(ray.direction.y,t,ray.origin.y),std::fma(ray.direction.z,t,ray.origin.z)};
 // An otherwise valid parameter can place the hit outside binary64 world
 // coordinates. Reject it before mutating the caller's output.
 if(!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z))return false;
 hit.t=t;hit.point=point;
 // Recover the radial vector before world-coordinate rounding. Only use the
 // local calculation when origin-center was exact (FastTwoSum residual zero).
 const auto exact_difference=[](double origin,double center,double offset){
  return std::abs(origin)>=std::abs(center)?origin-offset==center:offset+center==origin;
 };
 Vec3 radial=hit.point-sphere.center;
 if(exact_difference(ray.origin.x,sphere.center.x,original_oc.x)&&
    exact_difference(ray.origin.y,sphere.center.y,original_oc.y)&&
    exact_difference(ray.origin.z,sphere.center.z,original_oc.z)){
  radial={std::fma(ray.direction.x,t,original_oc.x),std::fma(ray.direction.y,t,original_oc.y),std::fma(ray.direction.z,t,original_oc.z)};
 }
 hit.normal=unit(radial/sphere.radius);hit.material=sphere.material;
 return true;
}
inline bool nearest_hit(const Ray& r,const std::vector<Sphere>& scene,double near_t,double far_t,Hit& result){
 bool found=false;Hit h;
 for(const auto& sphere:scene)if(intersect(r,sphere,near_t,far_t,h)){found=true;far_t=h.t;result=h;}
 return found;
}
struct Rng {
 std::uint32_t state=1;
 explicit Rng(std::uint32_t seed=1):state(seed?seed:1){}
 std::uint32_t next(){std::uint32_t v=state;v^=v<<13;v^=v>>17;v^=v<<5;state=v;return v;}
 double uniform(){return (next()+0.5)/4294967296.0;}
};
inline Vec3 cosine_hemisphere(Vec3 normal,Rng& rng){
 constexpr double pi=3.14159265358979323846;
 double angle=2*pi*rng.uniform(),u=rng.uniform(),r=std::sqrt(u);
 Vec3 n=unit(normal);
 Vec3 helper=std::abs(n.z)<0.9?Vec3{0,0,1}:Vec3{1,0,0};
 Vec3 tangent=unit(cross(helper,n)),bitangent=cross(n,tangent);
 return unit(tangent*(r*std::cos(angle))+bitangent*(r*std::sin(angle))+n*std::sqrt(1-u));
}
inline Vec3 trace(Ray ray,const std::vector<Sphere>& scene,Rng& rng,unsigned max_bounces=8,Vec3 sky={0.03,0.05,0.09}){
 Vec3 radiance{},throughput{1,1,1};
 max_bounces=(std::min)(max_bounces,64u);
 for(unsigned bounce=0;bounce<max_bounces;++bounce){
  Hit hit;
  if(!nearest_hit(ray,scene,0.0001,std::numeric_limits<double>::max(),hit)){
   return radiance+throughput.mul(sky);
  }
  radiance=radiance+throughput.mul(hit.material.emission);
  auto albedo=hit.material.albedo;
  if(!(std::isfinite(albedo.x)&&std::isfinite(albedo.y)&&std::isfinite(albedo.z)))break;
  albedo.x=std::clamp(albedo.x,0.0,1.0);albedo.y=std::clamp(albedo.y,0.0,1.0);albedo.z=std::clamp(albedo.z,0.0,1.0);
  throughput=throughput.mul(albedo);
  if(bounce>=3){
   double survive=std::clamp((std::max)({throughput.x,throughput.y,throughput.z}),0.05,0.95);
   if(rng.uniform()>survive)break;
   throughput=throughput/survive;
  }
  ray={hit.point+hit.normal*0.0001,cosine_hemisphere(hit.normal,rng)};
 }
 return radiance;
}
inline Vec3 pixel(unsigned x,unsigned y,unsigned w,unsigned h,const std::vector<Sphere>& scene,std::uint32_t seed,unsigned samples=16){
 if(!w||!h||!samples)return {};
 Rng rng(seed);Vec3 sum{};
 for(unsigned i=0;i<samples;++i){
  double u=(x+rng.uniform())/w,v=(y+rng.uniform())/h;
  auto direction=unit(Vec3{(2*u-1)*double(w)/h,1-2*v,-1.5});
  sum=sum+trace({{0,0,0},direction},scene,rng);
 }
 return sum/double(samples);
}
} // namespace mtb::lsr
