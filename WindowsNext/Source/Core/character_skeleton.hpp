#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace mtb::characters {
struct Vec3 {float x=0,y=0,z=0;};
struct Quaternion {float x=0,y=0,z=0,w=1;};
struct Bone {
 std::string name;
 std::int32_t parent=-1;
 Vec3 translation{};
 Quaternion rotation{};
 Vec3 scale{1,1,1};
};
struct Skin {
 std::vector<std::uint16_t> joints;
};
class Skeleton {
 std::vector<Bone> bones_;
 static bool finite(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
 static bool finite(Quaternion q){return std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z)&&std::isfinite(q.w);}
public:
 const std::vector<Bone>& bones()const{return bones_;}
 std::size_t size()const{return bones_.size();}
 bool valid()const{
  if(bones_.empty()||bones_.size()>1024)return false;
  std::unordered_set<std::string> names;
  for(std::size_t i=0;i<bones_.size();++i){
   const auto& b=bones_[i];
   if(b.name.empty()||b.name.size()>128||!names.insert(b.name).second||
      b.parent < -1||b.parent>=static_cast<std::int32_t>(i)||
      !finite(b.translation)||!finite(b.rotation)||!finite(b.scale)||
      std::fabs(b.rotation.x)+std::fabs(b.rotation.y)+std::fabs(b.rotation.z)+std::fabs(b.rotation.w)<1.0e-6f||
      std::fabs(b.scale.x)<1.0e-6f||std::fabs(b.scale.y)<1.0e-6f||std::fabs(b.scale.z)<1.0e-6f)return false;
  }
  return true;
 }
 bool assign(std::vector<Bone> bones){
  Skeleton candidate;candidate.bones_=std::move(bones);
  if(!candidate.valid())return false;
  bones_.swap(candidate.bones_);return true;
 }
 bool valid_skin(const Skin& skin)const{
  if(!valid()||skin.joints.empty()||skin.joints.size()>256)return false;
  std::unordered_set<std::uint16_t> unique;
  for(auto joint:skin.joints)if(joint>=bones_.size()||!unique.insert(joint).second)return false;
  return true;
 }
 bool apply_local_pose(const std::vector<Bone>& pose){
  if(pose.size()!=bones_.size())return false;
  Skeleton candidate;if(!candidate.assign(pose))return false;
  for(std::size_t i=0;i<pose.size();++i)
   if(pose[i].name!=bones_[i].name||pose[i].parent!=bones_[i].parent)return false;
  bones_.swap(candidate.bones_);return true;
 }
};
} // namespace mtb::characters
