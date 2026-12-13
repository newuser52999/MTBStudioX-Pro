#include "../Source/Core/sprite_character_set.hpp"
int main(){using namespace mtb::sprites;
 Atlas idle{16,16,1,{{0,0,16,16,100,0}}},walk{32,16,1,{{0,0,16,16,50,0},{16,0,16,16,50,0}}};
 AnimationSet set{&idle,&walk,&walk,&walk};
 CharacterAnimation a{{1,nullptr,0,0},set},b{{2,nullptr,0,0},set};
 a.moving=true;b.moving=false;
 std::vector<CharacterAnimation> chars{a,b};
 if(!unique_character_ids(chars)||!update_characters(chars,10))return 1;
 mtb::sim_make::AssetCatalog catalog;
 if(!catalog.add({101,mtb::sim_make::EngineId::Fighting,mtb::sim_make::AssetKind::Character,"Hero","Characters/hero.png","hash",mtb::sim_make::AssetState::Imported})||
    !catalog.add({102,mtb::sim_make::EngineId::Fighting,mtb::sim_make::AssetKind::Character,"Pending","Characters/pending.png","",mtb::sim_make::AssetState::Pending})||
    !catalog.add({103,mtb::sim_make::EngineId::Platformer,mtb::sim_make::AssetKind::Character,"Other engine","Characters/other.png","hash",mtb::sim_make::AssetState::Imported}))return 15;
 if(!catalog.add({104,mtb::sim_make::EngineId::Fighting,mtb::sim_make::AssetKind::Animation,"Hero idle","Animations/hero_idle.atlas","hash-idle",mtb::sim_make::AssetState::Imported})||
    !catalog.add({105,mtb::sim_make::EngineId::Fighting,mtb::sim_make::AssetKind::Animation,"Hero attack","Animations/hero_attack.atlas","hash-attack",mtb::sim_make::AssetState::Imported})||
    !catalog.add({106,mtb::sim_make::EngineId::Fighting,mtb::sim_make::AssetKind::Animation,"Pending walk","Animations/hero_walk.atlas","",mtb::sim_make::AssetState::Pending})||
    !catalog.add({107,mtb::sim_make::EngineId::Platformer,mtb::sim_make::AssetKind::Animation,"Wrong engine","Animations/other.atlas","hash",mtb::sim_make::AssetState::Imported}))return 17;
 AnimationSet imported_set{};
 if(!bind_imported_character_animation(catalog,mtb::sim_make::EngineId::Fighting,104,CharacterAnimationSlot::Idle,idle,imported_set)||
    !bind_imported_character_animation(catalog,mtb::sim_make::EngineId::Fighting,105,CharacterAnimationSlot::Attack,walk,imported_set)||
    imported_set.idle!=&idle||imported_set.attack!=&walk||
    bind_imported_character_animation(catalog,mtb::sim_make::EngineId::Fighting,106,CharacterAnimationSlot::Walk,walk,imported_set)||
    bind_imported_character_animation(catalog,mtb::sim_make::EngineId::Fighting,107,CharacterAnimationSlot::Run,walk,imported_set))return 18;
 TextureBinding catalog_texture{};
 if(!bind_imported_character_texture(catalog,mtb::sim_make::EngineId::Fighting,101,1,501,16,16,catalog_texture)||
    catalog_texture.object_id!=1||catalog_texture.texture_id!=501||
    bind_imported_character_texture(catalog,mtb::sim_make::EngineId::Fighting,102,2,502,16,16,catalog_texture)||
    bind_imported_character_texture(catalog,mtb::sim_make::EngineId::Fighting,103,3,503,16,16,catalog_texture)||
    bind_imported_character_texture(catalog,mtb::sim_make::EngineId::Fighting,101,0,501,16,16,catalog_texture)||
    bind_imported_character_texture(catalog,mtb::sim_make::EngineId::Fighting,101,1,0,16,16,catalog_texture))return 16;
 if(chars[0].binding.atlas!=&walk||chars[1].binding.atlas!=&idle)return 2;
 auto controller_state=chars[0].controller.snapshot();AnimationController restored_controller;
 if(!restored_controller.restore(controller_state)||restored_controller.state()!=chars[0].controller.state()||restored_controller.attack_active()!=chars[0].controller.attack_active())return 19;
 const auto valid_state=restored_controller.state();controller_state.state=static_cast<AnimationState>(255);if(restored_controller.restore(controller_state)||restored_controller.state()!=valid_state)return 20;
 controller_state={AnimationState::attack,false};if(restored_controller.restore(controller_state))return 21;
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
 // Restore the intentionally invalid facing before exercising render ordering.
 chars[1].facing=0;
 mtb::scene2d::Scene scene;
 if(!scene.add({1,{0,0,16,16},0.8})||!scene.add({2,{20,0,16,16},0.2}))return 10;
 auto commands=character_render_commands(scene,chars,{{1,11,16,16},{2,22,32,16}});
 if(commands.size()!=2||commands[0].sprite.id!=2||commands[0].texture_id!=22||commands[1].sprite.id!=1||commands[1].texture_id!=11)return 11;
 VertexBatch batch;
 const std::vector<TextureBinding> textures{{1,11,16,16},{2,22,32,16}};
 if(!prepare_character_batch(scene,chars,textures,100,100,batch)||batch.vertices.size()!=12||batch.ranges.size()!=2||batch.ranges[0].texture_id!=22||batch.ranges[1].texture_id!=11)return 12;
 if(prepare_character_batch(scene,chars,textures,100,100,batch,6)||batch.vertices.size()!=12)return 13;
 if(prepare_character_batch(scene,chars,textures,0,100,batch)||batch.vertices.size()!=12)return 14;
 return 0;
}
