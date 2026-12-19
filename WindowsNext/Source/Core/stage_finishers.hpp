#pragma once
#include "stage_effects.hpp"
#include "scene2d.hpp"
#include "frame_countdown.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace mtb::stage {
enum class FinisherKind {Acid,Ice,Lava,Machinery,Creature,Energy};
struct FinisherEvent {uint64_t id=0;FinisherKind kind=FinisherKind::Acid;double x=0,y=0,duration=1,elapsed=0,cooldown=0,cooldown_duration=0;bool active=false;};
class StageFinishers {
 std::vector<FinisherEvent> events_;uint64_t next_id_=1;
public:
 bool add(FinisherKind kind,double x,double y,double duration,double cooldown=0){
 if(static_cast<unsigned>(kind)>static_cast<unsigned>(FinisherKind::Energy)||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(duration)||duration<=0||duration>120||!std::isfinite(cooldown)||cooldown<0||cooldown>3600||events_.size()>=256||!next_id_)return false;
 events_.push_back({next_id_++,kind,x,y,duration,0,0,cooldown,false});return true;
 }
 bool activate(uint64_t id,StageEffects& effects){
 for(auto& e:events_)if(e.id==id&&!e.active&&e.cooldown<=0){EffectKind effect=EffectKind::Energy;switch(e.kind){case FinisherKind::Acid:effect=EffectKind::Acid;break;case FinisherKind::Ice:effect=EffectKind::Ice;break;case FinisherKind::Lava:effect=EffectKind::Fire;break;case FinisherKind::Machinery:effect=EffectKind::Sparks;break;case FinisherKind::Creature:effect=EffectKind::Debris;break;case FinisherKind::Energy:effect=EffectKind::Energy;break;}if(!effects.burst(effect,e.id,e.x,e.y,16,120,e.duration))return false;e.active=true;e.elapsed=0;e.cooldown_duration=e.cooldown_duration;return true;}return false;
 }
 bool advance(double dt){
 if(!std::isfinite(dt)||dt<0||dt>.25)return false;
 for(auto& e:events_){e.cooldown=mtb::gameplay::count_down(e.cooldown,dt);if(e.active){e.elapsed+=dt;if(mtb::gameplay::reached(e.elapsed,e.duration)){e.active=false;e.cooldown=e.cooldown_duration;}}}return true;
 }
 bool activate_overlapping(const scene2d::Bounds& actor,StageEffects& effects){
 if(!actor.valid()||actor.width<=0||actor.height<=0)return false;
 bool triggered=false;
 for(auto& e:events_)if(!e.active&&e.cooldown<=0&&e.x>=actor.x&&e.x<=actor.x+actor.width&&e.y>=actor.y&&e.y<=actor.y+actor.height){if(activate(e.id,effects))triggered=true;}
 return triggered;
 }
 bool active(uint64_t id)const{for(const auto& e:events_)if(e.id==id)return e.active;return false;}
 bool remove(uint64_t id){auto i=std::find_if(events_.begin(),events_.end(),[id](const auto& e){return e.id==id;});if(i==events_.end()||i->active)return false;events_.erase(i);return true;}
 void clear(){events_.clear();next_id_=1;}
 const std::vector<FinisherEvent>& all()const{return events_;}
 size_t size()const{return events_.size();}
};
}
