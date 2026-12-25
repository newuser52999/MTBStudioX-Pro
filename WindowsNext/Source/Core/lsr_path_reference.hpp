#pragma once
// MTB LSR original CPU reference path tracer. No external source code.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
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
inline Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline Vec3 unit(Vec3 v){double n=std::sqrt(dot(v,v));return n>0?v/n:Vec3{0,0,1};}
struct Ray{Vec3 origin,direction;};
struct Material{Vec3 albedo{0.8,0.8,0.8};Vec3 emission{};};
struct Sphere{Vec3 center;double radius=1;Material material;};
struct Hit {double t=0;Vec3 point,normal;Material material;};
inline bool intersect(const Ray& ray,const Sphere& sphere,double near_t,double far_t,Hit& hit){
 if(!(sphere.radius>0)||!(far_t>near_t))return false;
 Vec3 oc=ray.origin-sphere.center;
 double a=dot(ray.direction,ray.direction),b=dot(oc,ray.direction),c=dot(oc,oc)-sphere.radius*sphere.radius;
 if(!(a>0)||!std::isfinite(a)||!std::isfinite(b)||!std::isfinite(c))return false;
 const double scale=(std::max)({a,std::abs(b),std::abs(c)});
 int exponent=0;std::frexp(scale,&exponent);
 a=std::scalbn(a,-exponent);b=std::scalbn(b,-exponent);c=std::scalbn(c,-exponent);
 if(!(a>0))return false;
 const double ac=a*c;
 const double discriminant=std::fma(b,b,-ac)+std::fma(-a,c,ac);
 if(!(discriminant>=0)||!std::isfinite(discriminant))return false;
 const double sd=std::sqrt(discriminant),q=-b-std::copysign(sd,b);
 double t0=q==0?-b/a:q/a,t1=q==0?t0:c/q;
 if(t1<t0)std::swap(t0,t1);
 const auto valid=[&](double t){return std::isfinite(t)&&t>=near_t&&t<=far_t;};
 double t=valid(t0)?t0:t1;
 if(!valid(t))return false;
 hit.t=t;hit.point=ray.origin+ray.direction*t;hit.normal=unit((hit.point-sphere.center)/sphere.radius);hit.material=sphere.material;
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
