#include "../Source/Core/sprite_character_set.hpp"
int main(){using namespace mtb::sprites;
 Atlas idle{16,16,1,{{0,0,16,16,100,0}}},walk{32,16,1,{{0,0,16,16,50,0},{16,0,16,16,50,0}}};
 AnimationSet set{&idle,&walk,&walk,&walk};
 CharacterAnimation a{{1,nullptr,0,0},set},b{{2,nullptr,0,0},set};
 a.moving=true;b.moving=false;
 std::vector<CharacterAnimation> chars{a,b};
 if(!unique_character_ids(chars)||!update_characters(chars,10))return 1;
 if(chars[0].binding.atlas!=&walk||chars[1].binding.atlas!=&idle)return 2;
 chars[1].moving=true;if(!update_characters(chars,10)||chars[1].binding.atlas!=&walk)return 3;
 chars.push_back(chars[0]);if(unique_character_ids(chars))return 4;
 if(update_characters(chars,-1))return 5;
 const auto before=chars[0].binding.time_ms;
 if(update_characters(chars,10)||chars[0].binding.time_ms!=before)return 6;
 chars.pop_back();
 chars[0].controller.begin_attack();
 chars[0].moving=false;
 if(!update_characters(chars,100)||!chars[0].attack_completed||chars[0].controller.attack_active()||chars[0].binding.atlas!=&idle)return 7;
 if(!update_characters(chars,1)||chars[0].attack_completed)return 8;
 const auto saved=chars[0].binding.time_ms;chars[1].facing=99;
 if(update_characters(chars,10)||chars[0].binding.time_ms!=saved)return 9;
 mtb::scene2d::Scene scene;
 if(!scene.add({1,{0,0,16,16},0.8})||!scene.add({2,{20,0,16,16},0.2}))return 10;
 auto commands=character_render_commands(scene,chars,{{1,11,16,16},{2,22,32,16}});
 if(commands.size()!=2||commands[0].sprite.id!=2||commands[0].texture_id!=22||commands[1].sprite.id!=1||commands[1].texture_id!=11)return 11;
 return 0;
}
