#include "../Source/Core/audio_gameplay_events.hpp"
#include "../Source/Core/fighting_match_runtime.hpp"
#include "../Source/Core/platformer_controller.hpp"
#include "../Source/Core/platformer_abilities.hpp"
#include "../Source/Core/survival_runtime.hpp"
#include "../Source/Core/sim_make_runtime.hpp"
#include <array>
#include <vector>
using namespace mtb::audio;
int main(){
 std::array<float,8> pcm{{0.25f,0.25f,0.5f,0.5f,0.25f,0.25f,0.1f,0.1f}};
 AudioMixer mixer;AudioEventRouter router(&mixer);GameplayAudioEvents audio(&router);
 const AudioClipView clip{pcm.data(),4,48000,2};
 if(!router.bind(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike,clip))return 1;
 if(!router.bind(SpecialistAudioEngine::Fighting,SoundEvent::FightingDamage,clip))return 2;
 if(!router.bind(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerLand,clip))return 3;
 if(!router.bind(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerTransform,clip))return 4;
 if(!router.bind(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorFootstep,clip))return 5;
 if(!router.bind(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeTransit,clip))return 6;
 if(!router.bind(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeMilestone,clip))return 7;
 {
  using namespace mtb::fighting;
  MatchRuntime match;match.set_audio_events(&audio);
  if(!match.reset(TeamSize::Solo,100))return 8;
  InputCommand command;command.steps.push_back({0x1000,0,1,0,false});
  if(!match.add_command(1,{1,1,command})||!match.add_move(1,{1,3,0,1}))return 9;
  HitboxWorld world;
  if(!world.add({1,{0,0,10,10},0,true,true},1,HitboxRole::Attack)||
     !world.add({2,{1,1,10,10},0,true,true},2,HitboxRole::Hurt))return 10;
  mtb::input::GamepadState pad{};pad.connected=true;pad.buttons=0x1000;
  if(!match.tick(1,1,pad,world,1,2,10)||mixer.active_voices()!=2)return 11;
 }
 {
  using namespace mtb::platformer;
  Motion motion;motion.x=0;motion.y=9;motion.vy=20;
  std::vector<mtb::scene2d::Bounds> floor{{-20,10,40,10}};
  if(!advance_with_collision(motion,Tuning{},Input{},.1,1,1,floor,&audio)||!motion.grounded)return 12;
  AbilitySystem abilities;AbilityState state;AbilityEvent event;
  if(!abilities.cast(state,AbilityKind::Transform,2,0,event,&audio)||state.form!=2)return 13;
  if(mixer.active_voices()!=4)return 14;
 }
 {
  using namespace mtb::survival;
  SurvivalRuntime runtime;runtime.set_audio_events(&audio);
  if(!runtime.controls().select(ControlStyle::Modern)||!runtime.camera().select(CameraMode::Follow))return 15;
  std::vector<mtb::scene2d::Bounds> no_walls;
  ControlInput walking;walking.move_x=1;
  if(!runtime.advance(walking,.25,1,1,no_walls)||!runtime.advance(walking,.25,1,1,no_walls))return 16;
  if(mixer.active_voices()!=5)return 17;
 }
 {
  using namespace mtb::transport;
  SimMakeRuntime sim;sim.set_audio_events(&audio);auto& city=sim.world();
  if(!city.add_node({1,0,0,0})||!city.add_node({2,10,0,0})||
     !city.add_road({1,1,2,10,10,1,true}))return 18;
  if(!sim.transit().add_line(city,{1,1,2,1,0,5,10,true}))return 19;
  if(!sim.advance_frame(.1)||!sim.close_day(0,0)||mixer.active_voices()!=7)return 20;
 }
 return 0;
}
