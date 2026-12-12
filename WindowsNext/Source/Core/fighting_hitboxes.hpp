#pragma once
// Original fighting hitbox overlap adapter for MTBStudioX Pro.
// Broadphase only; gameplay damage and MTBX physics resolution are separate.
#include "scene2d.hpp"
#include <cstdint>
#include <vector>
namespace mtb::fighting {
enum class HitboxRole { Hurt, Attack, Solid };
struct Hitbox {
 std::uint64_t object_id=0;
 unsigned team=0;
 HitboxRole role=HitboxRole::Hurt;
};
class HitboxWorld {
 mtb::scene2d::Scene scene_;
 std::vector<Hitbox> roles_;
public:
 bool add(const mtb::scene2d::Object& object,unsigned team,HitboxRole role){
  if(team>2||(role!=HitboxRole::Hurt&&role!=HitboxRole::Attack&&role!=HitboxRole::Solid))return false;
  if(!scene_.add(object))return false;
  roles_.push_back({object.id,team,role});
  return true;
 }
 bool remove(std::uint64_t id){
  if(!scene_.remove(id))return false;
  for(auto it=roles_.begin();it!=roles_.end();++it){
   if(it->object_id==id){roles_.erase(it);break;}
  }
  return true;
 }
 std::vector<std::uint64_t> hurt_targets(std::uint64_t attack_id)const{
  std::vector<std::uint64_t> hits;
  const Hitbox* attacker=nullptr;
  for(const auto& r:roles_)if(r.object_id==attack_id){attacker=&r;break;}
  if(!attacker||attacker->role!=HitboxRole::Attack||attacker->team==0)return hits;
  for(const auto id:scene_.overlaps(attack_id)){
   for(const auto& r:roles_)if(r.object_id==id){
    if(r.role==HitboxRole::Hurt&&r.team!=0&&r.team!=attacker->team)hits.push_back(id);
    break;
   }
  }
  return hits;
 }
 const mtb::scene2d::Scene& scene()const{return scene_;}
};
}
