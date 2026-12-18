#pragma once
#include "hybrid_project_session.hpp"
#include "utf8_path.hpp"
#include "stage_state.hpp"
#include "video_scene_persistence.hpp"
#include <iomanip>
#include <sstream>
#include <istream>
#include <ostream>
#include <string>
#include <utility>

namespace mtb::sim_make {

inline constexpr std::size_t kMaxDialogueCues=10000;
// Language codes such as en, fr-CA or zh_Hant: letters, digits, '-' and '_'.
// Also stops a missing closing quote on the text from being read as a locale.
inline bool valid_dialogue_locale(const std::string& locale){
 if(locale.empty()||locale.size()>32)return false;
 for(char c:locale)
  if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;
 return true;
}

// Versioned, text-based project persistence. Load is transactional: the
// destination session is replaced only after every field validates.
inline bool save_project(std::ostream& out,const HybridProjectSession& session) {
 if(!session.open())return false;
 const auto& p=session.setup();
 const auto& ai=session.ai();
 const auto& assets=session.assets().records();
 if(assets.size()>100000||ai.sources().size()>10000||session.media_timeline().size()>10000)return false;
 MediaTimeline timeline_check;
 for(const auto& clip:session.media_timeline().clips())if(!timeline_check.add(clip,session.assets()))return false;
 out<<"MTBHYBRID 9\n"
    <<std::quoted(p.project_name)<<' '<<static_cast<unsigned>(p.engine)<<' '
    <<static_cast<unsigned>(p.dimension)<<' '<<static_cast<unsigned>(p.physics)<<' '
    <<p.offline_first<<' '<<p.online_enabled<<' '<<p.local_players<<'\n';
 out<<assets.size()<<'\n';
 for(const auto& a:assets)
  out<<a.id<<' '<<static_cast<unsigned>(a.engine)<<' '<<static_cast<unsigned>(a.kind)<<' '
     <<std::quoted(a.logical_name)<<' '<<std::quoted(a.relative_source)<<' '
     <<std::quoted(a.content_hash)<<' '<<static_cast<unsigned>(a.state)<<'\n';
 out<<static_cast<unsigned>(ai.provider())<<' '<<ai.enabled()<<' '<<ai.online_enabled()<<' '
    <<ai.research_enabled()<<' '<<ai.sources().size()<<'\n';
 for(const auto& source:ai.sources())
  out<<std::quoted(source.uri)<<' '<<std::quoted(source.version)<<' '
     <<std::quoted(source.title)<<'\n';
 const auto& audio_bindings=session.audio_bindings().records();
 if(audio_bindings.size()>29)return false;
 out<<audio_bindings.size()<<'\n'<<std::setprecision(9);
 for(const auto& binding:audio_bindings)
  out<<static_cast<unsigned>(binding.engine)<<' '<<static_cast<unsigned>(binding.event)<<' '
     <<binding.asset_id<<' '<<binding.gain<<'\n';
 const auto& clips=session.media_timeline().clips();
 out<<clips.size()<<'\n';
 for(const auto& clip:clips)
  out<<clip.id<<' '<<clip.track_id<<' '<<static_cast<unsigned>(clip.kind)<<' '
     <<clip.asset_id<<' '<<clip.start_ms<<' '<<clip.source_in_ms<<' '
     <<clip.duration_ms<<' '<<std::quoted(clip.text)<<'\n';
 const auto& stage=session.stage_config();
 if(!mtb::stage::valid_config(stage))return false;
 out<<std::setprecision(17)<<stage.camera_x<<' '<<stage.camera_y<<' '<<stage.zoom<<'\n';
 for(const auto& layer:stage.layers){const auto path=mtb::path_utf8(std::filesystem::path(layer.path));out<<std::quoted(path)<<' '<<layer.depth<<' '<<layer.x<<' '<<layer.y<<' '<<layer.visible<<'\n';}
 const auto& skeletons=session.character_skeletons();if(skeletons.size()>10000)return false;
 out<<skeletons.size()<<'\n';
 for(const auto& entry:skeletons){const auto& bones=entry.second.bones();if(!entry.first||bones.empty()||bones.size()>1024)return false;out<<entry.first<<' '<<bones.size()<<'\n';
  for(const auto& bone:bones)out<<std::quoted(bone.name)<<' '<<bone.parent<<' '<<bone.translation.x<<' '<<bone.translation.y<<' '<<bone.translation.z<<' '<<bone.rotation.x<<' '<<bone.rotation.y<<' '<<bone.rotation.z<<' '<<bone.rotation.w<<' '<<bone.scale.x<<' '<<bone.scale.y<<' '<<bone.scale.z<<'\n';
 }
 std::unordered_map<std::uint64_t,HybridProjectSession::StoredCharacterAnimation> animation_states=session.stored_character_animations();
 for(const auto& character:session.character_animations()){
  if(!character.binding.id)return false;
  animation_states[character.binding.id]={character.controller.snapshot(),character.playback.state()};
 }
 if(animation_states.size()>10000)return false;
 out<<animation_states.size()<<'\n'<<std::setprecision(17);
 for(const auto& entry:animation_states){
  const auto& controller=entry.second.controller;const auto& playback=entry.second.playback;
  if(!entry.first||static_cast<unsigned>(controller.state)>static_cast<unsigned>(mtb::sprites::AnimationState::attack)||
     controller.attack_active!=(controller.state==mtb::sprites::AnimationState::attack)||
     !std::isfinite(playback.time_ms)||playback.time_ms<0||!std::isfinite(playback.speed)||playback.speed<0||playback.speed>16)return false;
  out<<entry.first<<' '<<static_cast<unsigned>(controller.state)<<' '<<controller.attack_active<<' '
     <<playback.time_ms<<' '<<playback.speed<<' '<<playback.playing<<' '<<playback.looping<<'\n';
 }
 // Version 7: interactive stage objects and checkpoints, stored as one quoted
 // block in the stage state format so it reuses that format's validation.
 std::ostringstream stage_state;
 if(!mtb::stage::save_stage_state(stage_state,session.stage_objects(),session.stage_checkpoints()))return false;
 out<<std::quoted(stage_state.str())<<'\n';
 // Version 9: dialogue lines, then one quoted block of editable video scenes.
 const auto& cues=session.dialogue().cues();
 if(cues.size()>kMaxDialogueCues)return false;
 out<<cues.size()<<'\n';
 for(const auto& cue:cues){
  if(!valid_dialogue_locale(cue.locale))return false;
  out<<cue.id<<' '<<cue.start_ms<<' '<<cue.end_ms<<' '<<cue.voice_asset_id<<' '
     <<std::quoted(cue.text)<<' '<<std::quoted(cue.locale)<<'\n';
 }
 std::ostringstream video_scenes;
 if(!mtb::media::save_video_scenes(video_scenes,session.video_scenes()))return false;
 const auto video_scene_text=video_scenes.str();
 if(video_scene_text.size()>(8u<<20))return false;
 out<<std::quoted(video_scene_text)<<'\n';
 return static_cast<bool>(out);
}

namespace project_layout {
// Three branches each wrote their own "MTBHYBRID 8", so the number alone does
// not say what follows. Version 9 holds all of it; these name the older ones.
struct Layout {
 unsigned newest_kind;        // highest asset kind number the writer knew
 bool eleven_is_video;        // kind 11 meant Video, not today's Image
 bool scenes,dialogue;        // blocks after the stage state
 bool explicit_media;         // Image and Video kinds were already in use
};
inline constexpr Layout current{static_cast<unsigned>(AssetKind::FrameSequence),false,true,true,true};
inline constexpr Layout legacy{static_cast<unsigned>(AssetKind::UserInterface),false,false,false,false};
inline constexpr Layout v8_scenes{11,true,true,false,false};
inline constexpr Layout v8_dialogue{static_cast<unsigned>(AssetKind::UserInterface),false,false,true,false};
inline constexpr Layout v8_media{static_cast<unsigned>(AssetKind::FrameSequence),false,false,false,true};
}
inline bool load_project_body(std::istream& in,unsigned version,const project_layout::Layout& layout,
                              HybridProjectSession& destination) {
 ProjectSetup setup;unsigned engine=0,dimension=0,physics=0;
 if(!(in>>std::quoted(setup.project_name)>>engine>>dimension>>physics
        >>setup.offline_first>>setup.online_enabled>>setup.local_players))return false;
 if(engine>static_cast<unsigned>(mtb::sim_make::last_engine)||
    dimension>static_cast<unsigned>(WorldDimension::ThreeD)||
    physics>static_cast<unsigned>(mtb::stage::PhysicsProvider::External))return false;
 setup.engine=static_cast<EngineId>(engine);
 setup.dimension=static_cast<WorldDimension>(dimension);
 setup.physics=static_cast<mtb::stage::PhysicsProvider>(physics);
 HybridProjectSession candidate;
 if(!candidate.create(setup))return false;
 std::size_t asset_count=0;
 if(!(in>>asset_count)||asset_count>100000)return false;
 for(std::size_t i=0;i<asset_count;++i){
  AssetRecord a;unsigned aengine=0,kind=0,state=0;
  if(!(in>>a.id>>aengine>>kind>>std::quoted(a.logical_name)
        >>std::quoted(a.relative_source)>>std::quoted(a.content_hash)>>state))return false;
  if(aengine>static_cast<unsigned>(mtb::sim_make::last_engine)||
     kind>layout.newest_kind||
     state>static_cast<unsigned>(AssetState::Failed))return false;
  if(layout.eleven_is_video&&kind==11)kind=static_cast<unsigned>(AssetKind::Video);
  a.engine=static_cast<EngineId>(aengine);a.kind=static_cast<AssetKind>(kind);
  a.state=static_cast<AssetState>(state);
  if(!candidate.assets().add(a))return false;
 }
 unsigned provider=0;bool enabled=false,online=false,research=false;std::size_t source_count=0;
 if(!(in>>provider>>enabled>>online>>research>>source_count)||
    provider>static_cast<unsigned>(AiProvider::Remote)||source_count>10000)return false;
 if(!candidate.configure_ai(static_cast<AiProvider>(provider),enabled,online))return false;
 if(research&&!candidate.ai().set_research_enabled(true))return false;
 for(std::size_t i=0;i<source_count;++i){
  ResearchSource source;
  if(!(in>>std::quoted(source.uri)>>std::quoted(source.version)>>std::quoted(source.title)))return false;
  if(!candidate.ai().record_source(source))return false;
 }
 if(version>=2){
  std::size_t binding_count=0;
  if(!(in>>binding_count)||binding_count>29)return false;
  for(std::size_t i=0;i<binding_count;++i){
   unsigned binding_engine=0,binding_event=0;AudioAssetBinding binding;
   if(!(in>>binding_engine>>binding_event>>binding.asset_id>>binding.gain)||binding_engine>4||binding_event>=29)return false;
   binding.engine=static_cast<std::uint8_t>(binding_engine);
   binding.event=static_cast<std::uint8_t>(binding_event);
   if(candidate.audio_bindings().find(binding.engine,binding.event)!=nullptr)return false;
   if(!candidate.audio_bindings().bind(binding,candidate.assets()))return false;
  }
 }
 if(version>=3){
  std::size_t clip_count=0;
  if(!(in>>clip_count)||clip_count>10000)return false;
  for(std::size_t i=0;i<clip_count;++i){
   MediaTimelineClip clip;unsigned kind=0;
   if(!(in>>clip.id>>clip.track_id>>kind>>clip.asset_id>>clip.start_ms>>
        clip.source_in_ms>>clip.duration_ms>>std::quoted(clip.text))||
      kind>static_cast<unsigned>(MediaClipKind::Subtitle))return false;
   clip.kind=static_cast<MediaClipKind>(kind);
   // Files from before explicit media kinds may hold a clip whose asset has an
   // unrelated kind. Change only those records; one that already fits keeps its
   // kind, because the stage and character tools look it up by that kind.
   if(!layout.explicit_media&&clip.kind!=MediaClipKind::Subtitle&&clip.kind!=MediaClipKind::Audio){
    const auto* old=candidate.assets().find(clip.asset_id);
    const bool video=clip.kind==MediaClipKind::Video;
    if(old&&old->state==AssetState::Imported&&old->kind!=AssetKind::Audio&&
       !(video?holds_video(old->kind):holds_picture(old->kind))&&
       !candidate.assets().set_kind_for_legacy_migration(clip.asset_id,video?AssetKind::Video:AssetKind::Image))return false;
   }
   if(!candidate.add_media_clip(clip))return false;
  }
 }
 if(version>=4){
  mtb::stage::StageConfig stage;
  if(!(in>>stage.camera_x>>stage.camera_y>>stage.zoom))return false;
  for(auto& layer:stage.layers){std::string path;int visible=0;
   if(!(in>>std::quoted(path)>>layer.depth>>layer.x>>layer.y>>visible)||(visible!=0&&visible!=1))return false;
   try{layer.path=mtb::utf8_path(path).wstring();}catch(...){return false;}
   layer.visible=visible!=0;
  }
  if(!candidate.restore_stage_config(stage))return false;
 }
 if(version>=5){std::size_t skeleton_count=0;if(!(in>>skeleton_count)||skeleton_count>10000)return false;
  for(std::size_t i=0;i<skeleton_count;++i){std::uint64_t id=0;std::size_t bone_count=0;if(!(in>>id>>bone_count)||!id||!bone_count||bone_count>1024)return false;
   if(candidate.character_skeleton(id)!=nullptr)return false;
   std::vector<mtb::characters::Bone> bones; bones.reserve(bone_count);
   for(std::size_t j=0;j<bone_count;++j){mtb::characters::Bone bone;if(!(in>>std::quoted(bone.name)>>bone.parent>>bone.translation.x>>bone.translation.y>>bone.translation.z>>bone.rotation.x>>bone.rotation.y>>bone.rotation.z>>bone.rotation.w>>bone.scale.x>>bone.scale.y>>bone.scale.z))return false;bones.push_back(std::move(bone));}
   if(!candidate.restore_character_skeleton(id,bones))return false;
  }
 }
 if(version>=6){std::size_t animation_count=0;if(!(in>>animation_count)||animation_count>10000)return false;
  for(std::size_t i=0;i<animation_count;++i){std::uint64_t id=0;unsigned state=0;bool attack=false;mtb::sprites::PlaybackState playback;
   if(!(in>>id>>state>>attack>>playback.time_ms>>playback.speed>>playback.playing>>playback.looping)||!id||
      state>static_cast<unsigned>(mtb::sprites::AnimationState::attack))return false;
   if(candidate.stored_character_animations().count(id)!=0)return false;
   mtb::sprites::AnimationControllerState controller{static_cast<mtb::sprites::AnimationState>(state),attack};
   if(!candidate.restore_stored_character_animation(id,controller,playback))return false;
  }
 }
 if(version>=7){std::string text;
  if(!(in>>std::quoted(text))||text.size()>(64u<<20))return false;
  std::istringstream state(text);mtb::stage::InteractiveStage objects;mtb::stage::StageCheckpointSystem checkpoints;
  if(!mtb::stage::load_stage_state(state,objects,checkpoints)||!candidate.restore_stage_state(objects,checkpoints))return false;
 }
 if(layout.dialogue){std::size_t cue_count=0;
  if(!(in>>cue_count)||cue_count>kMaxDialogueCues)return false;
  for(std::size_t i=0;i<cue_count;++i){mtb::audio::DialogueCue cue;
   if(!(in>>cue.id>>cue.start_ms>>cue.end_ms>>cue.voice_asset_id>>std::quoted(cue.text)>>std::quoted(cue.locale)))return false;
   // add() refuses a zero or repeated id, empty or over-long text, and bad timing.
   if(!valid_dialogue_locale(cue.locale)||!candidate.dialogue().add(std::move(cue)))return false;
  }
 }
 if(layout.scenes){std::string text;
  if(!(in>>std::quoted(text))||text.size()>(8u<<20))return false;
  std::istringstream scenes(text);
  if(!mtb::media::load_video_scenes(scenes,candidate.video_scenes()))return false;
 }
 in>>std::ws;if(!in.eof())return false;
 destination=std::move(candidate);
 return true;
}

inline bool load_project(std::istream& in,HybridProjectSession& destination) {
 std::string magic;unsigned version=0;
 if(!(in>>magic>>version)||magic!="MTBHYBRID"||version<1||version>9)return false;
 if(version==9)return load_project_body(in,version,project_layout::current,destination);
 if(version<8)return load_project_body(in,version,project_layout::legacy,destination);
 // Each version 8 writer ends the file differently (a quoted block, a count, or
 // nothing) and the reader insists on reaching the end, so one layout can fit.
 std::ostringstream rest;rest<<in.rdbuf();
 const auto text=rest.str();
 for(const auto& layout:{project_layout::v8_scenes,project_layout::v8_dialogue,project_layout::v8_media}){
  std::istringstream body(text);
  if(load_project_body(body,version,layout,destination))return true;
 }
 return false;
}

} // namespace mtb::sim_make