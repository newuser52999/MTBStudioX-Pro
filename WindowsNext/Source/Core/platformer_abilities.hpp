#pragma once
#include "frame_countdown.hpp"
#include "audio_gameplay_events.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace mtb::platformer {
enum class AbilityKind : unsigned { Projectile, Shield, Heal, Blink, Transform, Summon, Count };
struct AbilitySpec { double mana_cost=0,cooldown=0,duration=0,power=0; };
struct AbilityState {
 double health=100,max_health=100,mana=100,max_mana=100;
 double x=0,y=0,shield_seconds=0;
 std::uint32_t form=0,summons=0;
 std::array<double,static_cast<unsigned>(AbilityKind::Count)> cooldowns{};
 // Seconds each active summon has left: slots [0, summons), oldest first.
 // A summon leaves when its time runs out, freeing its slot.
 std::array<double,16> summon_seconds{};
};
struct AbilityEvent { AbilityKind kind=AbilityKind::Projectile; double x=0,y=0,power=0,duration=0; std::uint32_t form=0; };
class AbilitySystem {
 // Timers counted down in frame steps leave rounding residue (4 s at 1/60 s a
 // step leaves about 1e-15 s), which kept a cooldown or shield one extra frame
 // at some frame rates and not others. Anything under a microsecond is done.
 static constexpr double finished_below=mtb::gameplay::timer_finished_below;
 static double count_down(double seconds,double dt) {
  return mtb::gameplay::count_down(seconds,dt);
 }
 std::array<AbilitySpec,static_cast<unsigned>(AbilityKind::Count)> specs_{{
  {12,0.35,0,20},{18,4,3,0},{20,6,0,25},{15,2,0,0},{25,8,0,0},{30,10,12,1}
 }};
public:
 bool configure(AbilityKind kind,const AbilitySpec& spec) {
  const auto i=static_cast<unsigned>(kind);
  if(i>=specs_.size()||!std::isfinite(spec.mana_cost)||spec.mana_cost<0||
     !std::isfinite(spec.cooldown)||spec.cooldown<0||spec.cooldown>3600||
     !std::isfinite(spec.duration)||spec.duration<0||spec.duration>3600||
     !std::isfinite(spec.power)||spec.power<0)return false;
  // A summon that never left would hold one of the 16 slots for good.
  if(kind==AbilityKind::Summon&&spec.duration<=0)return false;
  specs_[i]=spec;return true;
 }
 bool cast(AbilityState& state,AbilityKind kind,double target_x,double target_y,AbilityEvent& event,mtb::audio::GameplayAudioEvents* audio_events=nullptr) const {
  const auto i=static_cast<unsigned>(kind);
  if(i>=specs_.size()||!std::isfinite(state.health)||!std::isfinite(state.max_health)||
     !std::isfinite(state.mana)||!std::isfinite(state.max_mana)||
     state.health<0||state.max_health<=0||state.health>state.max_health||
     state.mana<0||state.max_mana<0||state.mana>state.max_mana||
     !std::isfinite(state.x)||!std::isfinite(state.y)||
     !std::isfinite(target_x)||!std::isfinite(target_y)||
     !std::isfinite(state.cooldowns[i])||state.cooldowns[i]!=0||
     !std::isfinite(state.shield_seconds)||state.shield_seconds<0||state.mana<specs_[i].mana_cost)return false;
  AbilityState next=state;
  AbilityEvent output{kind,target_x,target_y,specs_[i].power,specs_[i].duration,0};
  next.mana-=specs_[i].mana_cost;
  next.cooldowns[i]=specs_[i].cooldown;
  switch(kind) {
   case AbilityKind::Projectile: break;
   case AbilityKind::Shield: next.shield_seconds=std::max(next.shield_seconds,specs_[i].duration);break;
   case AbilityKind::Heal: next.health=std::min(next.max_health,next.health+specs_[i].power);break;
   case AbilityKind::Blink: next.x=target_x;next.y=target_y;break;
   case AbilityKind::Transform:
    if(target_x<0||target_x>static_cast<double>(UINT32_MAX)||std::floor(target_x)!=target_x)return false;
    next.form=static_cast<std::uint32_t>(target_x);output.form=next.form;break;
   case AbilityKind::Summon:
    if(next.summons>=next.summon_seconds.size())return false;
    next.summon_seconds[next.summons]=specs_[i].duration;
    ++next.summons;break;
   case AbilityKind::Count:return false;
  }
  state=next;event=output;
  if(audio_events){if(kind==AbilityKind::Transform)audio_events->platformer_transform();else audio_events->platformer_ability();}
  return true;
 }
 bool advance(AbilityState& state,double dt) const {
  if(!std::isfinite(dt)||dt<0||dt>.25||!std::isfinite(state.shield_seconds)||state.shield_seconds<0||
     state.summons>state.summon_seconds.size())return false;
  for(const auto cooldown:state.cooldowns)if(!std::isfinite(cooldown)||cooldown<0)return false;
  for(std::uint32_t s=0;s<state.summons;++s)
   if(!std::isfinite(state.summon_seconds[s])||state.summon_seconds[s]<0)return false;
  for(auto& cooldown:state.cooldowns)cooldown=count_down(cooldown,dt);
  state.shield_seconds=count_down(state.shield_seconds,dt);
  std::uint32_t kept=0;
  for(std::uint32_t s=0;s<state.summons;++s) {
   const double left=count_down(state.summon_seconds[s],dt);
   if(left>0)state.summon_seconds[kept++]=left;
  }
  for(std::uint32_t s=kept;s<state.summon_seconds.size();++s)state.summon_seconds[s]=0;
  state.summons=kept;
  return true;
 }
};
} // namespace mtb::platformer
