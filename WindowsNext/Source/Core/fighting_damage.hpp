#pragma once
#include "fighting_move_execution.hpp"
#include "fighting_hitboxes.hpp"
namespace mtb::fighting {
struct Health {unsigned hp=1000;bool blocking=false;};
struct DamageTarget {std::uint64_t hurtbox=0;Health health{};};
class AttackDamage {
 std::vector<std::uint64_t> hit_;
 unsigned hits_=0;
public:
 void begin_move(){hit_.clear();}
 unsigned hits()const{return hits_;}
 void reset_combo(){hits_=0;}
 unsigned resolve(const MoveExecution& move,const HitboxWorld& world,std::uint64_t attackbox,unsigned damage,std::vector<DamageTarget>& targets){
 if(!move.hitbox_active()||!damage)return 0;
 unsigned count=0;
 for(auto id:world.hurt_targets(attackbox)){
 if(std::find(hit_.begin(),hit_.end(),id)!=hit_.end())continue;
 for(auto& t:targets)if(t.hurtbox==id&&t.health.hp){
 unsigned amount=t.health.blocking?damage/4:damage;
 t.health.hp-=std::min(t.health.hp,amount);hit_.push_back(id);++count;if(!t.health.blocking&&hits_!=UINT32_MAX)++hits_;break;
 }
 }return count;
 }
};
}
