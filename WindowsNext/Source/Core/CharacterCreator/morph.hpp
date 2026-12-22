// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include <vector>
#include <sstream>
#include <string>
#include <cmath>
#include <cstdint>
#include <locale>
#include <utility>
namespace mtb::character::geometry {
struct Vec3 { double x{},y{},z{}; };
struct Delta { std::size_t index; Vec3 offset; };
inline bool finite(Vec3 v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
inline bool load_target(std::istream& in, std::size_t count, std::vector<Delta>& out) {
 if(count==0 || count>1000000) return false;
 std::vector<Delta> next; std::vector<bool> seen(count); std::string line;
 while(std::getline(in,line)) {
  if(line.size()>4096) return false;
  auto p=line.find_first_not_of(" \t\r"); if(p==std::string::npos||line[p]=='#') continue;
  std::istringstream s(line); s.imbue(std::locale::classic());
  std::int64_t i{}; double x{},z{},ny{}; std::string extra;
  if(!(s>>i>>x>>z>>ny)|| (s>>extra) || i<0 || static_cast<std::uint64_t>(i)>=count || !finite({x,-ny,z})) return false;
  auto k=static_cast<std::size_t>(i); if(seen[k]) return false; seen[k]=true;
  next.push_back({k,{x,-ny,z}});
 }
 if(in.bad()||!in.eof()) return false;
 out=std::move(next); return true;
}
inline bool apply_target(const std::vector<Vec3>& base,const std::vector<Delta>& target,double weight,std::vector<Vec3>& out) {
 if(!std::isfinite(weight)||weight<0||weight>1||base.size()>1000000||target.size()>base.size()) return false;
 auto next=base; std::vector<bool> seen(base.size());
 for(auto v:base) if(!finite(v)) return false;
 for(auto d:target){ if(d.index>=next.size()||seen[d.index]||!finite(d.offset)) return false; seen[d.index]=true;
 auto& v=next[d.index]; v.x+=weight*d.offset.x; v.y+=weight*d.offset.y; v.z+=weight*d.offset.z; if(!finite(v)) return false; }
 out=std::move(next); return true;
}
}
