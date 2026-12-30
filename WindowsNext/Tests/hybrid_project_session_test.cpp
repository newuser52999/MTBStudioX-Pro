#include "../Source/Core/hybrid_project_session.hpp"
#include "../Source/Core/stage_generation_session.hpp"
#include "../Source/AppShell/stage_object_editor.hpp"
int main(){
 using namespace mtb::sim_make;
 HybridProjectSession session;
 if(session.open()||session.ai().enabled()||session.ai().research_enabled())return 1;
 ProjectSetup setup;setup.project_name="SIM MAKE City";setup.engine=EngineId::TransportTycoon;
 setup.physics=mtb::stage::PhysicsProvider::None;
 if(!session.create(setup)||!session.open()||session.engines().selected()!=EngineId::TransportTycoon)return 2;
 mtb::sprites::Atlas atlas{16,16,1,{{0,0,16,16,100,0}}};
 mtb::sprites::CharacterAnimation character;character.binding.id=700;character.binding.atlas=&atlas;
 if(!session.add_character_animation(character))return 14;
 std::vector<mtb::characters::Bone> bones{{"root",-1,{0,0,0},{0,0,0,1},{1,1,1}},{"spine",0,{0,1,0},{0,0,0,1},{1,1,1}}};
 if(!session.set_character_skeleton(700,bones)||!session.has_character_skeleton(700)||!session.set_character_skin(700,{{0,1}}))return 15;
 auto pose=bones;pose[1].translation.y=1.5f;
 if(!session.apply_character_pose(700,pose)||session.character_skeleton(700)->bones()[1].translation.y!=1.5f)return 16;
 pose[1].parent=1;
 if(session.apply_character_pose(700,pose)||session.character_skeleton(700)->bones()[1].parent!=0)return 17;
 if(!session.remove_character_animation(700)||session.has_character_skeleton(700)||session.remove_character_animation(700))return 19;
 if(!session.add_asset({1,EngineId::TransportTycoon,AssetKind::Building,"Town Hall","Assets/Buildings/townhall.glb","",AssetState::Pending}))return 3;
 if(session.add_asset({2,EngineId::Platformer,AssetKind::Character,"Hero","Assets/Hero.fbx","",AssetState::Pending}))return 4;
 if(session.configure_ai(AiProvider::Remote,true,true))return 5;
 if(!session.configure_ai(AiProvider::Local,true,false)||!session.ai().enabled())return 6;
 if(!session.ai().set_research_enabled(true)||!session.ai().record_source({"https://docs.example.test","v1","API reference"}))return 7;
 if(!session.select_engine(EngineId::Fighting)||session.engines().selected()!=EngineId::Fighting||
    session.setup().physics!=mtb::stage::PhysicsProvider::MTBX)return 8;
 if(!session.add_asset({3,EngineId::Fighting,AssetKind::Character,"Fighter","Assets/Fighter.fbx","",AssetState::Pending}))return 9;
 if(!session.select_engine(EngineId::TransportTycoon)||
    session.setup().physics!=mtb::stage::PhysicsProvider::None)return 10;
 if(!session.select_engine(EngineId::Fighting)||
    session.setup().physics!=mtb::stage::PhysicsProvider::MTBX)return 11;
 if(session.assets().count(EngineId::TransportTycoon)!=1||session.assets().count(EngineId::Fighting)!=1)return 12;
 // The stage editor updates the project's stage directly; images need not be catalog assets.
 mtb::stage::StageConfig editor_stage;editor_stage.layers[0].path=L"D:/Art/sky.png";editor_stage.zoom=2;
 if(!session.update_stage_config(editor_stage)||session.stage_config().layers[0].path!=editor_stage.layers[0].path||session.stage_config().zoom!=2)return 14;
 auto invalid_stage=editor_stage;invalid_stage.zoom=0;
 if(session.update_stage_config(invalid_stage)||session.stage_config().zoom!=2)return 15;
 // Interactive stage objects and checkpoints belong to the open project.
 mtb::stage::InteractiveStage objects;mtb::stage::InteractiveObject door;door.visual.id=40;door.visual.bounds={0,0,10,40};door.kind=mtb::stage::ObjectKind::Door;
 mtb::stage::StageCheckpointSystem checkpoints;
 if(!objects.add(door)||!checkpoints.add(7,32,64)||!checkpoints.activate(7))return 16;
 if(!session.restore_stage_state(objects,checkpoints)||session.stage_objects().size()!=1||session.stage_checkpoints().active_id()!=7)return 17;
 HybridProjectSession closed;
 if(closed.update_stage_config(editor_stage)||closed.restore_stage_state(objects,checkpoints))return 18;
 ProjectSetup fresh;fresh.project_name="Fresh";fresh.engine=EngineId::Platformer;
 HybridProjectSession reused;
 if(!reused.create(fresh)||!reused.update_stage_config(editor_stage)||!reused.restore_stage_state(objects,checkpoints))return 19;
 if(!reused.create(fresh)||reused.stage_objects().size()!=0||reused.stage_checkpoints().size()!=0||!reused.stage_config().layers[0].path.empty())return 20;
 ProjectSetup bad;bad.project_name="bad";bad.engine=EngineId::TransportTycoon;
 if(session.create(bad))return 13;
 // Generated terrain must not overwrite project data without permission.
 mtb::stage::StageGenerationRequest request;request.segments=8;
 if(mtb::stage::generate_project_stage(closed,request))return 21;
 if(!mtb::stage::generate_project_stage(reused,request)||reused.stage_objects().size()!=8)return 22;
 mtb::stage::CheckpointState spawn;
 if(!reused.stage_checkpoints().active(spawn)||spawn.id!=1||spawn.x!=4||spawn.y!=352||
    !mtb::app::stage_edit::check_stage(reused.stage_objects(),reused.stage_checkpoints()).playable())return 70;
 if(!reused.stage_checkpoints().add(9,32,64))return 23;
 request.segments=4;
 if(mtb::stage::generate_project_stage(reused,request)||reused.stage_objects().size()!=8||reused.stage_checkpoints().size()!=2)return 24;
 request.segments=0;
 if(mtb::stage::generate_project_stage(reused,request,true)||reused.stage_objects().size()!=8||reused.stage_checkpoints().size()!=2)return 25;
 request.segments=4;
 if(!mtb::stage::generate_project_stage(reused,request,true)||reused.stage_objects().size()!=4||reused.stage_checkpoints().size()!=1||reused.stage_checkpoints().active_id()!=1)return 26;
 mtb::stage::StagePlay play;
 if(mtb::stage::load_project_stage_play(closed,play))return 27;
 if(!mtb::stage::load_project_stage_play(reused,play)||play.stage().size()!=4||play.checkpoint()!=1||play.player().x!=4)return 28;
 if(!play.update(1.0/60.0,mtb::stage::PlayInput{})||!play.restart()||play.stage().size()!=4)return 29;
 // At a narrow rising segment, the player spans two tiles. Start above both.
 request.segment_width=16;request.segments=2;request.seed=2;request.preset=mtb::stage::GenerationPreset::Hills;
 if(!mtb::stage::generate_project_stage(reused,request,true)||
    !reused.stage_checkpoints().active(spawn)||spawn.x!=0||spawn.y!=344||
    !mtb::app::stage_edit::check_stage(reused.stage_objects(),reused.stage_checkpoints()).playable()||
    !mtb::stage::load_project_stage_play(reused,play))return 71;
 for(int i=0;i<240;++i)if(!play.update(1.0/120.0,{}))return 72;
 if(!play.player().grounded||play.deaths()!=0||!play.restart()||play.checkpoint()!=1)return 73;
 request.segment_width=16.1;request.segments=24;
 if(!mtb::stage::generate_project_stage(reused,request,true)||
    !mtb::app::stage_edit::check_stage(reused.stage_objects(),reused.stage_checkpoints()).playable())return 74;
 // Subtracting the player's height and adding it back can round into the floor.
 request.preset=mtb::stage::GenerationPreset::Plains;
 for(double floor_y:{0.1,-99.96,400.0}){
  request.ground_y=floor_y;
  if(!mtb::stage::generate_project_stage(reused,request,true)||
     !reused.stage_checkpoints().active(spawn)||
     spawn.y+mtb::stage::StagePlay::player_height>floor_y||
     !mtb::app::stage_edit::check_stage(reused.stage_objects(),reused.stage_checkpoints()).playable()||
     !mtb::stage::load_project_stage_play(reused,play))return 75;
  for(int i=0;i<240;++i)if(!play.update(1.0/120.0,{}))return 76;
  if(!play.player().grounded||play.deaths()!=0||!play.restart()||play.player().y!=spawn.y)return 77;
 }
 return 0;
}
