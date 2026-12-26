#pragma once
#include "stage_character_health.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <utility>
#include <unordered_map>
namespace mtb::stage {
struct CheckpointState {std::uint64_t id=0;double x=0,y=0;bool active=false;};
class StageCheckpointSystem {
 std::unordered_map<std::uint64_t,CheckpointState> checkpoints_;
 std::uint64_t active_id_=0;
public:
 bool add(std::uint64_t id,double x,double y){
 if(!id||!std::isfinite(x)||!std::isfinite(y)||checkpoints_.count(id)||checkpoints_.size()>=4096)return false;
 checkpoints_.emplace(id,CheckpointState{id,x,y,false});return true;
 }
 bool activate(std::uint64_t id){
 auto i=checkpoints_.find(id);if(i==checkpoints_.end())return false;
 if(active_id_&&checkpoints_.count(active_id_))checkpoints_[active_id_].active=false;
 active_id_=id;i->second.active=true;return true;
 }
 std::uint64_t active_id()const{return active_id_;}
 bool active(CheckpointState& out)const{auto i=checkpoints_.find(active_id_);if(!active_id_||i==checkpoints_.end())return false;out=i->second;return true;}
 // Puts the character at the active checkpoint, standing still, at full
 // health. All or nothing: on false the body (position and speed) and the
 // health are as they were. The body is read first, so a provider that
 // takes the position but refuses the speed gets the old position back.
 bool respawn(PhysicsBridge& physics,CharacterHealth& health,std::uint64_t character_id){
 CheckpointState point;PhysicsBodyState before;
 if(!active(point)||!physics.read_character(character_id,before))return false;
 if(!physics.set_character_position(character_id,point.x,point.y))return false;
 if(!physics.set_character_velocity(character_id,0,0)){physics.set_character_position(character_id,before.x,before.y);return false;}
 health.reset();return true;
 }
 bool remove(std::uint64_t id){auto i=checkpoints_.find(id);if(i==checkpoints_.end())return false;if(active_id_==id)active_id_=0;checkpoints_.erase(i);return true;}
 std::vector<CheckpointState> snapshot()const{std::vector<CheckpointState> out;out.reserve(checkpoints_.size());for(const auto& item:checkpoints_)out.push_back(item.second);std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a.id<b.id;});return out;}
 bool restore(const std::vector<CheckpointState>& states,std::uint64_t active_id){
 if(states.size()>4096)return false;
 std::unordered_map<std::uint64_t,CheckpointState> next;
 for(auto s:states){s.active=false;if(!s.id||!std::isfinite(s.x)||!std::isfinite(s.y)||!next.emplace(s.id,s).second)return false;}
 if(active_id){auto i=next.find(active_id);if(i==next.end())return false;i->second.active=true;}
 checkpoints_=std::move(next);active_id_=active_id;return true;
 }
 std::size_t size()const{return checkpoints_.size();}
};
}
