#pragma once
#include "stage_objects.hpp"
#include "frame_countdown.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace mtb::stage {
enum class EffectKind {Debris,Smoke,Sparks,Fire,Acid,Ice,Energy};
struct StageEffect {uint64_t id=0,source_id=0;EffectKind kind=EffectKind::Debris;double x=0,y=0,vx=0,vy=0,life=1,age=0,size=1;bool active=true;};
class StageEffects {
 std::vector<StageEffect> effects_;uint64_t next_id_=1;size_t capacity_=4096;
public:
 // Fastest an effect may start moving, in stage units a second. A finite but
 // enormous speed (1e300) turned the position into infinity on the next step,
 // and the renderer got an effect at inf.
 static constexpr double max_speed=1e6;
 bool set_capacity(size_t n){if(!n||n>65536||n<effects_.size())return false;capacity_=n;return true;}
 bool spawn(EffectKind kind,uint64_t source,double x,double y,double vx,double vy,double life,double size=1){
 if(static_cast<unsigned>(kind)>static_cast<unsigned>(EffectKind::Energy)||effects_.size()>=capacity_||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(vx)||!std::isfinite(vy)||std::abs(vx)>max_speed||std::abs(vy)>max_speed||!std::isfinite(life)||life<=0||life>3600||!std::isfinite(size)||size<=0||size>10000||!next_id_)return false;
 effects_.push_back({next_id_++,source,kind,x,y,vx,vy,life,0,size,true});return true;
 }
 bool burst(EffectKind kind,uint64_t source,double x,double y,unsigned count,double speed,double life){
 if(!count||count>256||!std::isfinite(speed)||speed<0||speed>10000||effects_.size()+count>capacity_)return false;
 const auto old=effects_.size();const uint64_t old_id=next_id_;
 for(unsigned i=0;i<count;++i){double a=6.283185307179586*double(i)/count;if(!spawn(kind,source,x,y,std::cos(a)*speed,std::sin(a)*speed,life)){effects_.resize(old);next_id_=old_id;return false;}}
 return true;
 }
 bool advance(double dt,double gravity=980){
 if(!std::isfinite(dt)||dt<0||dt>.25||!std::isfinite(gravity)||std::abs(gravity)>100000)return false;
 for(auto& e:effects_)if(e.active){e.age+=dt;e.vy+=gravity*dt;e.x+=e.vx*dt;e.y+=e.vy*dt;if(mtb::gameplay::reached(e.age,e.life)||!std::isfinite(e.x)||!std::isfinite(e.y)||!std::isfinite(e.vy))e.active=false;}
 effects_.erase(std::remove_if(effects_.begin(),effects_.end(),[](const auto& e){return !e.active;}),effects_.end());return true;
 }
 bool emit_destruction(const InteractiveObject& object,unsigned count=12,double speed=160,double life=1.2){return burst(EffectKind::Debris,object.visual.id,object.visual.bounds.x+object.visual.bounds.width*.5,object.visual.bounds.y+object.visual.bounds.height*.5,count,speed,life);}
 size_t room()const{return effects_.size()<capacity_?capacity_-effects_.size():0;}
 const std::vector<StageEffect>& all()const{return effects_;}
 size_t size()const{return effects_.size();}
 void clear(){effects_.clear();}
 bool damage_and_emit(InteractiveStage& stage,uint64_t object_id,unsigned amount){
 const auto* before=stage.find(object_id);
 if(!before||before->kind!=ObjectKind::Destructible||!before->enabled||!before->health||!amount)return false;
 const InteractiveObject snapshot=*before;
 // Reserve the debris that will fit before the stage changes, so a failed
 // allocation is thrown before the crate is damaged, never after.
 if(amount>=snapshot.health)effects_.reserve(effects_.size()+std::min<size_t>(12,room()));
 bool destroyed=false;if(!stage.damage(object_id,amount,destroyed))return false;
 // The hit happened, so report it whatever the debris does. Debris is only a
 // look: when the effect list is nearly full, the crate breaks into as many
 // pieces as still fit (before, it broke with no debris at all and the call
 // said it had failed, although the crate was already damaged or gone).
 if(destroyed){const unsigned pieces=static_cast<unsigned>(std::min<size_t>(12,room()));if(pieces)emit_destruction(snapshot,pieces);}
 return true;
 }

};
}
