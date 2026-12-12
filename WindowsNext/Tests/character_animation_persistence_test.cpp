#include "../Source/Core/hybrid_project_persistence.hpp"
#include <sstream>

int main(){
 using namespace mtb::sim_make;
 HybridProjectSession source;
 ProjectSetup setup;setup.project_name="Character animation persistence";
 setup.engine=EngineId::Fighting;
 if(!source.create(setup))return 1;

 mtb::sprites::Atlas atlas{16,16,1,{{0,0,16,16,100,0}}};
 mtb::sprites::CharacterAnimation character;
 character.binding.id=501;
 character.binding.atlas=&atlas;
 character.controller.begin_attack();
 character.playback.set_speed(1.25);
 character.playback.set_loop(false);
 character.playback.seek(37.5,100);
 character.playback.play();
 if(!source.add_character_animation(character))return 2;

 std::stringstream data;
 if(!save_project(data,source))return 3;
 HybridProjectSession restored;
 if(!load_project(data,restored)||!restored.open())return 4;
 const auto& pending=restored.stored_character_animations();
 const auto found=pending.find(501);
 if(found==pending.end()||pending.size()!=1)return 5;
 if(found->second.controller.state!=mtb::sprites::AnimationState::attack||
    !found->second.controller.attack_active||
    found->second.playback.time_ms!=37.5||
    found->second.playback.speed!=1.25||
    !found->second.playback.playing||found->second.playback.looping)return 6;

 mtb::sprites::CharacterAnimation rebound;
 rebound.binding.id=501;
 rebound.binding.atlas=&atlas;
 if(!restored.add_character_animation(rebound)||!restored.stored_character_animations().empty())return 7;
 mtb::sprites::AnimationControllerState controller;
 mtb::sprites::PlaybackState playback;
 if(!restored.snapshot_character_animation(501,controller,playback))return 8;
 if(controller.state!=mtb::sprites::AnimationState::attack||
    !controller.attack_active||playback.time_ms!=37.5||
    playback.speed!=1.25||!playback.playing||playback.looping)return 9;

 mtb::sprites::AnimationControllerState invalid{static_cast<mtb::sprites::AnimationState>(255),false};
 if(restored.restore_character_animation(501,invalid,playback))return 10;
 return 0;
}
