#pragma once
#include "stage_physics_bridge.hpp"
#include "frame_countdown.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace mtb::stage {
class CharacterHealth {
 double maximum_=100,current_=100,invulnerability_=0,invulnerability_duration_=.75;
public:
 CharacterHealth()=default;
 CharacterHealth(double maximum,double invulnerability_duration=.75){configure(maximum,invulnerability_duration);}
 bool configure(double maximum,double invulnerability_duration=.75){
 if(!std::isfinite(maximum)||maximum<=0||maximum>1e9||!std::isfinite(invulnerability_duration)||invulnerability_duration<0||invulnerability_duration>60)return false;
 maximum_=maximum;current_=maximum;invulnerability_=0;invulnerability_duration_=invulnerability_duration;return true;
 }
 double current()const{return current_;}
 double maximum()const{return maximum_;}
 double invulnerability_remaining()const{return invulnerability_;}
 bool alive()const{return current_>0;}
 bool apply_damage(double amount){
 if(!std::isfinite(amount)||amount<0||amount>1e9)return false;
 if(amount==0||!alive()||invulnerability_>0)return true;
 current_=(std::max)(0.0,current_-amount);invulnerability_=invulnerability_duration_;return true;
 }
 bool apply_healing(double amount){
 if(!std::isfinite(amount)||amount<0||amount>1e9)return false;
 if(!alive())return false;
 current_=(std::min)(maximum_,current_+amount);return true;
 }
 bool advance(double dt){
 if(!std::isfinite(dt)||dt<0||dt>.25)return false;
 invulnerability_=mtb::gameplay::count_down(invulnerability_,dt);return true;
 }
 void reset(){current_=maximum_;invulnerability_=0;}
 // Cannot be hurt for this long (or longer, if already protected).
 bool protect(double seconds){
 if(!std::isfinite(seconds)||seconds<0||seconds>60)return false;
 invulnerability_=(std::max)(invulnerability_,seconds);return true;
 }
 bool apply_stage_hazards(const PhysicsBridge& physics,const InteractiveStage& stage,std::uint64_t character_id,const scene2d::Bounds& bounds,double dt){
 PhysicsBridge::CharacterContact contact;if(!physics.query_character_contacts(stage,character_id,bounds,dt,contact))return false;
 return apply_damage(contact.hazard_damage);
 }
};
}
