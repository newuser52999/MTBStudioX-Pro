#include "../Source/Core/hybrid_project_persistence.hpp"
#include "../Source/Core/stage_generation_session.hpp"
#include <sstream>
int main(){
 using namespace mtb::sim_make;
 HybridProjectSession original;
 ProjectSetup setup;setup.project_name="Fighting project with spaces";
 setup.engine=EngineId::Fighting;setup.dimension=WorldDimension::ThreeD;
 setup.physics=mtb::stage::PhysicsProvider::MTBX;setup.online_enabled=true;setup.local_players=4;
 if(!original.create(setup))return 1;
 mtb::media::EditableVideoScene clone_scene;
 clone_scene.id=501;clone_scene.source_video_asset_id=1;
 clone_scene.source_start_ms=100;clone_scene.source_end_ms=900;
 clone_scene.timeline_start_ms=250;clone_scene.name="Clone \"scene\" one";
 clone_scene.thumbnail_relative_path="Thumbnails/VideoScenes/scene_501.png";
 if(!original.video_scenes().add(clone_scene))return 60;
 if(!original.dialogue().add({7,1000,2500,"A line","en",2}))return 61;
 mtb::stage::StageConfig stage;stage.camera_x=125.5;stage.camera_y=-42.25;stage.zoom=1.75;stage.layers[0].path=L"Assets/Stages/City skyline.png";stage.layers[0].depth=0.35;stage.layers[0].x=12.0;stage.layers[0].y=-4.0;stage.layers[0].visible=false;
 if(!original.restore_stage_config(stage))return 17;
 std::vector<mtb::characters::Bone> saved_bones{{"root",-1,{1,2,3},{0,0,0,1},{1,1,1}},{"spine",0,{0,1,0},{0,0.1f,0,0.995f},{1,1,1}},{"head",1,{0,1,0},{0,0,0,1},{1,1,1}}};
 if(!original.restore_character_skeleton(9001,saved_bones))return 19;
 mtb::sprites::Atlas idle{16,16,1,{{0,0,16,16,100,0}}};
 mtb::sprites::CharacterAnimation animation;animation.binding.id=9001;animation.binding.atlas=&idle;animation.controller.begin_attack();animation.playback.set_speed(1.25);animation.playback.set_loop(false);animation.playback.seek(37.5,100);animation.playback.play();
 if(!original.add_character_animation(animation))return 21;
 if(!original.add_asset({1,EngineId::Fighting,AssetKind::Character,"Hero One","Assets/Characters/hero one.fbx","sha256:abc",AssetState::Imported}))return 2;
 if(!original.add_asset({2,EngineId::Fighting,AssetKind::Audio,"Theme","Assets/Audio/theme.wav","fnv1a64:1234",AssetState::Imported}))return 3;
 if(!original.audio_bindings().bind({0,0,2,0.75f},original.assets()))return 14;
 if(!original.configure_ai(AiProvider::Local,true,false)||!original.ai().set_research_enabled(true)||
    !original.ai().record_source({"https://docs.example.test/api","v2","Engine API reference"}))return 4;
 mtb::stage::InteractiveStage stage_objects;
 mtb::stage::InteractiveObject gate;gate.visual.id=70;gate.visual.bounds={10,20,30,40};gate.kind=mtb::stage::ObjectKind::Door;gate.locked=true;gate.required_key=5;gate.door_progress=0.25;
 mtb::stage::InteractiveObject spikes;spikes.visual.id=71;spikes.visual.bounds={50,60,70,8};spikes.kind=mtb::stage::ObjectKind::Hazard;spikes.damage_per_second=12.5;
 mtb::stage::StageCheckpointSystem stage_checkpoints;
 if(!stage_objects.add(gate)||!stage_objects.add(spikes)||!stage_checkpoints.add(80,1.5,2.5)||!stage_checkpoints.add(81,300,-40)||!stage_checkpoints.activate(81))return 42;
 if(!original.restore_stage_state(stage_objects,stage_checkpoints))return 43;
 std::stringstream file;
 if(!save_project(file,original))return 5;
 const std::string saved_text=file.str();
 HybridProjectSession restored;
 if(!load_project(file,restored)||!restored.open())return 6;
 if(restored.setup().project_name!=setup.project_name||restored.setup().engine!=setup.engine||
    restored.setup().dimension!=setup.dimension||restored.setup().local_players!=4||
    restored.assets().count(EngineId::Fighting)!=2)return 7;
 const auto& restored_stage=restored.stage_config();
 if(restored_stage.camera_x!=125.5||restored_stage.camera_y!=-42.25||restored_stage.zoom!=1.75||restored_stage.layers[0].path!=L"Assets/Stages/City skyline.png"||restored_stage.layers[0].depth!=0.35||restored_stage.layers[0].x!=12.0||restored_stage.layers[0].y!=-4.0||restored_stage.layers[0].visible)return 18;
 const auto* restored_gate=restored.stage_objects().find(70);const auto* restored_spikes=restored.stage_objects().find(71);
 mtb::stage::CheckpointState restored_checkpoint;
 if(restored.stage_objects().size()!=2||!restored_gate||!restored_gate->locked||restored_gate->required_key!=5||restored_gate->door_progress!=0.25||
    !restored_spikes||restored_spikes->kind!=mtb::stage::ObjectKind::Hazard||restored_spikes->damage_per_second!=12.5||
    restored.stage_checkpoints().size()!=2||!restored.stage_checkpoints().active(restored_checkpoint)||restored_checkpoint.id!=81||restored_checkpoint.y!=-40)return 44;
 const auto* restored_clone_scene=restored.video_scenes().find(501);
 if(!restored_clone_scene||restored.video_scenes().scenes().size()!=1||
    restored_clone_scene->source_video_asset_id!=1||
    restored_clone_scene->source_start_ms!=100||restored_clone_scene->source_end_ms!=900||
    restored_clone_scene->timeline_start_ms!=250||restored_clone_scene->name!="Clone \"scene\" one"||
    restored_clone_scene->thumbnail_relative_path!="Thumbnails/VideoScenes/scene_501.png")return 62;
 if(restored.dialogue().size()!=1||restored.dialogue().cues()[0].text!="A line"||restored.dialogue().cues()[0].voice_asset_id!=2)return 63;
 const auto* restored_skeleton=restored.character_skeleton(9001);
 if(!restored_skeleton||restored_skeleton->size()!=3||restored_skeleton->bones()[0].translation.x!=1.0f||restored_skeleton->bones()[1].name!="spine"||restored_skeleton->bones()[1].rotation.y<0.099f||restored_skeleton->bones()[1].rotation.y>0.101f)return 20;
 const auto& stored=restored.stored_character_animations();if(stored.size()!=1||stored.find(9001)==stored.end()||stored.at(9001).controller.state!=mtb::sprites::AnimationState::attack||!stored.at(9001).playback.playing||stored.at(9001).playback.time_ms!=37.5||stored.at(9001).playback.speed!=1.25||stored.at(9001).playback.looping)return 22;
 mtb::sprites::CharacterAnimation rebound;rebound.binding.id=9001;rebound.binding.atlas=&idle;if(!restored.add_character_animation(rebound)||!restored.stored_character_animations().empty())return 23;
 mtb::sprites::AnimationControllerState rebound_controller;mtb::sprites::PlaybackState rebound_playback;if(!restored.snapshot_character_animation(9001,rebound_controller,rebound_playback)||rebound_controller.state!=mtb::sprites::AnimationState::attack||!rebound_playback.playing||rebound_playback.time_ms!=37.5||rebound_playback.speed!=1.25||rebound_playback.looping)return 24;
 if(!restored.assets().find(1)||restored.assets().find(1)->content_hash!="sha256:abc"||
    restored.assets().find(1)->state!=AssetState::Imported)return 8;
 if(!restored.ai().enabled()||!restored.ai().research_enabled()||
    restored.ai().sources().size()!=1||restored.ai().sources()[0].version!="v2")return 9;
 const auto* binding=restored.audio_bindings().find(0,0);
 if(!binding||binding->asset_id!=2||binding->gain<0.749f||binding->gain>0.751f)return 15;
 std::stringstream legacy("MTBHYBRID 1\n\"Legacy project\" 0 2 1 1 0 1\n0\n0 0 0 0 0\n");
 HybridProjectSession legacy_loaded;
 if(!load_project(legacy,legacy_loaded)||legacy_loaded.setup().project_name!="Legacy project"||
    !legacy_loaded.audio_bindings().records().empty())return 16;
 HybridProjectSession preserved;
 ProjectSetup keep;keep.project_name="Keep this";keep.engine=EngineId::Platformer;
 if(!preserved.create(keep))return 10;
 std::stringstream corrupt("MTBHYBRID 1\n\\\"broken\\\" 99 0 0 1 0 1\n0\n0 0 0 0 0\n");
 if(load_project(corrupt,preserved)||preserved.setup().project_name!="Keep this")return 11;
 std::stringstream trailing;save_project(trailing,original);trailing<<"unexpected";
 if(load_project(trailing,preserved)||preserved.setup().project_name!="Keep this")return 12;
 std::stringstream empty;
 if(save_project(empty,HybridProjectSession{}))return 13;

 // Backward compatibility across MTBHYBRID versions 2..5 and rejection of unsupported versions.
 std::stringstream v2("MTBHYBRID 2\n\"V2 project\" 0 2 1 1 0 1\n1\n2 0 4 \"Theme\" \"Audio/theme.wav\" \"fnv1a64:1234\" 1\n0 0 0 0 0\n1\n0 0 2 0.5\n");
 HybridProjectSession v2_loaded;
 if(!load_project(v2,v2_loaded)||v2_loaded.setup().project_name!="V2 project"||!v2_loaded.audio_bindings().find(0,0))return 25;
 std::stringstream v3("MTBHYBRID 3\n\"V3 project\" 3 0 0 1 0 1\n1\n10 3 2 \"Intro\" \"Video/intro.mp4\" \"h\" 1\n0 0 0 0 0\n0\n1\n100 1 0 10 0 0 500 \"\"\n");
 HybridProjectSession v3_loaded;
 if(!load_project(v3,v3_loaded)||v3_loaded.media_timeline().size()!=1||v3_loaded.media_timeline().clips()[0].id!=100)return 26;
 auto& loaded_clock=v3_loaded.media_playback();
 if(loaded_clock.timeline()!=&v3_loaded.media_timeline()||loaded_clock.duration_ms()!=500||
    !loaded_clock.play()||!loaded_clock.seek(125)||loaded_clock.active_clips().size()!=1)return 41;
 std::stringstream v0("MTBHYBRID 0\n\"Bad ver\" 0 2 1 1 0 1\n0\n0 0 0 0 0\n");
 std::stringstream v10("MTBHYBRID 10\n\"Future ver\" 0 2 1 1 0 1\n0\n0 0 0 0 0\n");
 if(load_project(v0,preserved)||load_project(v10,preserved)||preserved.setup().project_name!="Keep this")return 27;

 // Two builds wrote different version 8 files: one ends with dialogue lines,
 // the other with the quoted video scenes. Both open, with the other part empty.
 if(saved_text.compare(0,12,"MTBHYBRID 9\n")!=0)return 45;
 const auto dialogue_block=saved_text.rfind("\n1\n7 1000 2500 ");
 const auto scene_block=saved_text.rfind("\"MTBVIDEO_SCENES 1");
 if(dialogue_block==std::string::npos||scene_block==std::string::npos||dialogue_block>scene_block)return 64;
 const auto as_version=[&](char digit,const std::string& tail){
  auto text=saved_text.substr(0,dialogue_block+1)+tail;text[10]=digit;return text;};
 const auto opens=[](const std::string& text,HybridProjectSession& into){std::stringstream in(text);return load_project(in,into);};
 const auto lines=saved_text.substr(dialogue_block+1,scene_block-dialogue_block-1),scenes=saved_text.substr(scene_block);
 HybridProjectSession v8_dialogue,v8_scenes,v7_loaded;
 if(!opens(as_version('8',lines),v8_dialogue)||v8_dialogue.dialogue().size()!=1||!v8_dialogue.video_scenes().scenes().empty())return 65;
 if(!opens(as_version('8',"0\n"),v8_dialogue)||v8_dialogue.dialogue().size()!=0)return 66;
 if(!opens(as_version('8',scenes),v8_scenes)||v8_scenes.dialogue().size()!=0||!v8_scenes.video_scenes().find(501))return 67;
 if(!opens(as_version('7',""),v7_loaded)||v7_loaded.dialogue().size()!=0||!v7_loaded.video_scenes().scenes().empty())return 68;
 // An old file saved again becomes version 9 and keeps its data.
 std::stringstream upgraded;HybridProjectSession upgraded_loaded;
 if(!save_project(upgraded,v8_scenes)||upgraded.str().compare(0,12,"MTBHYBRID 9\n")!=0||
    !load_project(upgraded,upgraded_loaded)||!upgraded_loaded.video_scenes().find(501))return 69;
 // Asset kind numbers are part of the file format.
 static_assert(static_cast<int>(AssetKind::UserInterface)==10&&static_cast<int>(AssetKind::Image)==11&&
               static_cast<int>(AssetKind::Video)==12&&static_cast<int>(AssetKind::FrameSequence)==13);
 const auto with_kind=[](std::string text,const char* kind){
  const std::string from="\n2 0 4 \"Theme\"";const auto at=text.find(from);
  return at==std::string::npos?std::string():text.replace(at,from.size(),std::string("\n2 0 ")+kind+" \"Theme\"");};
 const auto unbound=[](std::string text){   // the sound binding needs asset 2 to be audio
  const auto at=text.find("\n1\n0 0 2 0.75\n");return at==std::string::npos?std::string():text.replace(at,14,"\n0\n");};
 const auto kind_of=[&](const std::string& text){HybridProjectSession s;
  return opens(text,s)&&s.assets().find(2)?static_cast<int>(s.assets().find(2)->kind):-1;};
 if(kind_of(unbound(with_kind(as_version('8',scenes),"11")))!=12||kind_of(unbound(with_kind(as_version('8',lines),"11")))!=-1||
    kind_of(unbound(with_kind(as_version('7',""),"11")))!=-1||kind_of(unbound(with_kind(as_version('8',scenes),"12")))!=-1||
    kind_of(unbound(with_kind(saved_text,"11")))!=11||kind_of(unbound(with_kind(saved_text,"12")))!=12||
    kind_of(unbound(with_kind(saved_text,"14")))!=-1)return 71;

 // Version 8 never has both, version 9 always has both, in that order.
 auto bad_scenes=scenes;bad_scenes.replace(1,17,"MTBVIDEO_SCENES 2");
 for(const auto& text:{as_version('8',""),as_version('8',lines+scenes),as_version('8',bad_scenes),as_version('7',lines),
                       as_version('9',lines),as_version('9',scenes),as_version('9',scenes+lines),as_version('9',lines+bad_scenes)})
  if(opens(text,preserved)||preserved.setup().project_name!="Keep this")return 70;

 // Version 6 projects have no stage state block and load with an empty stage.
 auto v6_text=saved_text;
 v6_text.replace(0,12,"MTBHYBRID 6\n");
 const auto state_block=v6_text.rfind("\"MTB_STAGE_STATE_1");
 if(state_block==std::string::npos)return 46;
 v6_text.erase(state_block);
 std::stringstream v6(v6_text);HybridProjectSession v6_loaded;
 if(!load_project(v6,v6_loaded)||v6_loaded.stage_objects().size()!=0||v6_loaded.stage_checkpoints().size()!=0||v6_loaded.stage_config().zoom!=1.75)return 47;
 // A damaged stage state block rejects the whole load and keeps the open project.
 auto damaged_text=saved_text;
 const auto magic=damaged_text.rfind("MTB_STAGE_STATE_1");
 if(magic==std::string::npos)return 48;
 damaged_text.replace(magic,17,"MTB_STAGE_STATE_9");
 std::stringstream damaged(damaged_text);
 if(load_project(damaged,preserved)||preserved.setup().project_name!="Keep this")return 49;
 auto missing_text=saved_text.substr(0,saved_text.rfind("\"MTB_STAGE_STATE_1"));
 std::stringstream missing(missing_text);
 if(load_project(missing,preserved)||preserved.setup().project_name!="Keep this")return 50;

 // Reject duplicate audio bindings, duplicate skeleton IDs, and duplicate animation IDs.
 std::stringstream dup_bind("MTBHYBRID 2\n\"Dup bind\" 0 2 1 1 0 1\n1\n2 0 4 \"Theme\" \"Audio/theme.wav\" \"h\" 1\n0 0 0 0 0\n2\n0 0 2 0.5\n0 0 2 0.75\n");
 if(load_project(dup_bind,preserved)||preserved.setup().project_name!="Keep this")return 28;
 std::stringstream dup_skel("MTBHYBRID 5\n\"Dup skel\" 0 2 1 1 0 1\n0\n0 0 0 0 0\n0\n0\n0 0 1\n");
 for(int l=0;l<64;++l)dup_skel<<"\"\" 0 0 0 1\n";
 dup_skel<<"2\n9001 1\n\"root\" -1 0 0 0 0 0 0 1 1 1 1\n9001 1\n\"root2\" -1 0 0 0 0 0 0 1 1 1 1\n";
 if(load_project(dup_skel,preserved)||preserved.setup().project_name!="Keep this")return 29;
 std::stringstream dup_anim("MTBHYBRID 6\n\"Dup anim\" 0 2 1 1 0 1\n0\n0 0 0 0 0\n0\n0\n0 0 1\n");
 for(int l=0;l<64;++l)dup_anim<<"\"\" 0 0 0 1\n";
 dup_anim<<"0\n2\n9001 0 0 0 1 0 1\n9001 1 0 0 1 0 1\n";
 if(load_project(dup_anim,preserved)||preserved.setup().project_name!="Keep this")return 30;
 // Generated terrain must survive project serialization without geometry changes.
 mtb::stage::StageGenerationRequest generated;generated.preset=mtb::stage::GenerationPreset::Hills;generated.segments=24;
 if(!mtb::stage::generate_project_stage(original,generated,true))return 51;
 std::stringstream terrain_file;
 HybridProjectSession terrain_loaded;
 if(!save_project(terrain_file,original)||!load_project(terrain_file,terrain_loaded)||terrain_loaded.stage_objects().size()!=24||terrain_loaded.stage_checkpoints().size()!=1)return 52;
 mtb::stage::CheckpointState generated_spawn;
 if(!terrain_loaded.stage_checkpoints().active(generated_spawn)||generated_spawn.id!=1||generated_spawn.x!=4||generated_spawn.y!=352)return 70;
 mtb::stage::StagePlay generated_play;
 if(!mtb::stage::load_project_stage_play(terrain_loaded,generated_play)||generated_play.checkpoint()!=1)return 71;
 for(unsigned i=1;i<=24;++i){
  const auto* a=original.stage_objects().find(i);const auto* b=terrain_loaded.stage_objects().find(i);
  if(!a||!b||a->visual.bounds.x!=b->visual.bounds.x||a->visual.bounds.y!=b->visual.bounds.y||a->visual.bounds.width!=b->visual.bounds.width||a->visual.bounds.height!=b->visual.bounds.height||a->kind!=b->kind)return 53;
 }
 return 0;
}
