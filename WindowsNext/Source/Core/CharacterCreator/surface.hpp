// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include "morph.hpp"
#include <array>
#include <span>
namespace mtb::character::geometry {
struct UV { double u{},v{}; };
using Triangle=std::array<std::size_t,3>;
struct Frame { Vec3 normal,tangent; double handedness; };
inline Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec3 scale(Vec3 a,double s){return {a.x*s,a.y*s,a.z*s};}
inline double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline void add(Vec3& a,Vec3 b){a.x+=b.x;a.y+=b.y;a.z+=b.z;}
inline bool unit(Vec3& a){double l=std::hypot(a.x,a.y,a.z);if(!std::isfinite(l)||l<=1e-20)return false;a=scale(a,1/l);return finite(a);}
// Input vertices must already be split at UV seams and hard normal edges.
inline bool surface_frames(std::span<const Vec3> p,std::span<const UV> uv,std::span<const Triangle> tris,std::vector<Frame>& out){
 if(p.empty()||p.size()>1000000||uv.size()!=p.size()||tris.size()>2000000)return false;
 for(std::size_t i=0;i<p.size();++i)if(!finite(p[i])||!std::isfinite(uv[i].u)||!std::isfinite(uv[i].v))return false;
 std::vector<Vec3> n(p.size()),t(p.size()),b(p.size());
 for(auto f:tris){auto [i,j,k]=f;if(i>=p.size()||j>=p.size()||k>=p.size()||i==j||j==k||i==k)return false;
 auto e=sub(p[j],p[i]),g=sub(p[k],p[i]),c=cross(e,g);if(!finite(c))return false;
 double area=std::hypot(c.x,c.y,c.z);if(!std::isfinite(area))return false;if(area<=1e-20)continue;
 double u=uv[j].u-uv[i].u,v=uv[j].v-uv[i].v,w=uv[k].u-uv[i].u,z=uv[k].v-uv[i].v,d=u*z-v*w;
 if(!std::isfinite(d))return false;
 for(auto h:f)add(n[h],c);
 if(std::abs(d)<=1e-20)continue;
 auto s=scale(sub(scale(e,z),scale(g,v)),area/d),r=scale(sub(scale(g,u),scale(e,w)),area/d);
 if(!finite(s)||!finite(r))return false;
 for(auto h:f){add(t[h],s);add(b[h],r);}
 }
 std::vector<Frame> next;next.reserve(p.size());
 for(std::size_t i=0;i<p.size();++i){if(!finite(n[i])||!finite(t[i])||!finite(b[i]))return false;
 if(!unit(n[i]))n[i]={0,0,1};
 auto q=sub(t[i],scale(n[i],dot(n[i],t[i])));if(!finite(q))return false;
 if(!unit(q)){q=cross(std::abs(n[i].x)<0.9?Vec3{1,0,0}:Vec3{0,1,0},n[i]);if(!unit(q))return false;}
 double h=dot(cross(n[i],q),b[i]);if(!std::isfinite(h))return false;next.push_back({n[i],q,h<0?-1.0:1.0});}
 out=std::move(next);return true;
}
}
