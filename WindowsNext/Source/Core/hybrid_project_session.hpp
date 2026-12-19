#pragma once
#include "sim_make_asset_catalog.hpp"
#include "sim_make_asset_browser.hpp"
#include "stage_config.hpp"
#include "stage_editor_runtime_bridge.hpp"
#include "stage_state.hpp"
#include "sim_make_character_model_import.hpp"
#include "sprite_character_set.hpp"
#include "character_skeleton.hpp"
#include "dialogue_track.hpp"
#include <unordered_map>
#include "sim_make_ai_policy.hpp"
#include "media_timeline.hpp"
#include "video_scene_list.hpp"
#include "video_source_asset_resolver.hpp"
#include "video_scene_asset_binding.hpp"
#include "video_scene_timeline_editor.hpp"
#include "video_scene_preview_controller.hpp"
#include "video_scene_autosave.hpp"
#include "media_timeline_playback.hpp"
#include "media_timeline_video_sync.hpp"
#include "media_timeline_subtitle_sync.hpp"
#include "media_timeline_image_sync.hpp"
#include "media_timeline_audio_sync.hpp"
#include "media_timeline_mixer_sink.hpp"
#include "audio_waveform.hpp"
#ifdef _WIN32
#include "image_wic.hpp"
#endif
#include "image_budget.hpp"
#include <atomic>
#include <memory>
#include <limits>
#include <algorithm>
#include <cstdint>
#include <vector>
#include <utility>

namespace mtb::sim_make {

// Per-project composition point shared by the four engines. AI and research
// remain disabled until the project owner explicitly opts in.
class HybridProjectSession {
 EngineRegistry engines_;
 AssetCatalog assets_;
 AudioBindingCatalog audio_bindings_;
 AssetBrowser asset_browser_;
 CharacterModelImport character_import_;
 std::vector<mtb::sprites::CharacterAnimation> character_animations_;
 std::unordered_map<std::uint64_t,mtb::characters::Skeleton> character_skeletons_;
 ProjectTimeline media_;
 mtb::media::VideoSceneList video_scenes_;
 MediaTimelineAudioSync media_audio_sync_;
 MediaTimelineVideoSync media_video_sync_;
 MediaTimelineSubtitleSync media_subtitle_sync_;
 MediaTimelineImageSync media_image_sync_;
 mtb::stage::StageConfig stage_config_{};
 mtb::stage::StageEditorRuntimeBridge stage_runtime_;
 mtb::stage::InteractiveStage stage_objects_;
 mtb::stage::StageCheckpointSystem stage_checkpoints_;
 mtb::audio::DialogueTrack dialogue_;
 AiPolicy ai_;
 ProjectSetup setup_{};
public:
 struct StoredCharacterAnimation { mtb::sprites::AnimationControllerState controller{}; mtb::sprites::PlaybackState playback{}; };
private:
 std::unordered_map<std::uint64_t,StoredCharacterAnimation> stored_character_animations_;
 bool open_=false;
 std::uint64_t generation_=0;
 static std::uint64_t next_generation(){static std::atomic<std::uint64_t> last{0};return ++last;}
public:
 bool open()const{return open_;}
 // Different for every project created or loaded, even in the same session object.
 std::uint64_t generation()const{return generation_;}
 const ProjectSetup& setup()const{return setup_;}
 EngineRegistry& engines(){return engines_;}
 const EngineRegistry& engines()const{return engines_;}
 AssetCatalog& assets(){return assets_;}
 const AssetCatalog& assets()const{return assets_;}
 AudioBindingCatalog& audio_bindings(){return audio_bindings_;}
 const AudioBindingCatalog& audio_bindings()const{return audio_bindings_;}
 AssetBrowserPage search_assets(const AssetBrowserQuery& query)const{return asset_browser_.search(assets_,query);}
 mtb::media::VideoSceneList& video_scenes(){return video_scenes_;}
 const mtb::media::VideoSceneList& video_scenes()const{return video_scenes_;}
 std::unique_ptr<mtb::media::VideoSceneTimelineEditor>
 make_video_scene_timeline_editor(){
  if(!open_)return {};
  return std::unique_ptr<mtb::media::VideoSceneTimelineEditor>(
      new mtb::media::VideoSceneTimelineEditor(video_scenes_));
 }
 std::unique_ptr<mtb::media::VideoScenePreviewController>
 make_video_scene_preview_controller()const{
  if(!open_)return {};
  return std::unique_ptr<mtb::media::VideoScenePreviewController>(
      new mtb::media::VideoScenePreviewController(video_scenes_));
 }
 std::unique_ptr<mtb::media::VideoSceneRecoveryStore>
 make_video_scene_recovery_store(
     const std::filesystem::path& project_root)const{
  if(!open_)return {};
  std::unique_ptr<mtb::media::VideoSceneRecoveryStore> store(
      new mtb::media::VideoSceneRecoveryStore(project_root));
  if(!store->ready())return {};
  return store;
 }
 bool restore_video_scene_recovery(
     const std::filesystem::path& project_root,
     mtb::media::VideoSceneWorkspaceState* workspace=nullptr){
  if(!open_)return false;
  mtb::media::VideoSceneRecoveryStore store(project_root);
  return store.restore(video_scenes_,workspace);
 }
 mtb::media::VideoSourceResolution resolve_video_source(
     const std::filesystem::path& project_root,std::uint64_t asset_id)const {
  if(!open_)return {};
  return mtb::media::VideoSourceAssetResolver(project_root).resolve(assets_,asset_id);
 }
 bool reconnect_video_source(const std::filesystem::path& project_root,
                             std::uint64_t asset_id,
                             const std::filesystem::path& relocated_file) {
  if(!open_)return false;
  return mtb::media::VideoSourceAssetResolver(project_root).reconnect(
      assets_,asset_id,relocated_file);
 }
 template<class DurationProvider>
 mtb::media::VideoSceneBindingReport validate_video_scene_bindings(
     const std::filesystem::path& project_root,
     DurationProvider&& duration_provider)const {
  if(!open_)return {};
  const mtb::media::VideoSourceAssetResolver resolver(project_root);
  return mtb::media::validate_video_scene_bindings(
      video_scenes_,assets_,resolver,std::forward<DurationProvider>(duration_provider));
 }
 MediaTimeline& media_timeline(){return media_.clips;}
 const MediaTimeline& media_timeline()const{return media_.clips;}
 // The playhead can run to the end of the last dialogue line as well as the
 // last clip, so a line placed after the clips can be previewed.
 void sync_dialogue_extent(){
  std::uint64_t end=0;
  for(const auto& cue:dialogue_.cues())end=std::max(end,cue.end_ms);
  media_.clock.set_tail_ms(end);
 }
 MediaTimelinePlayback& media_playback(){sync_dialogue_extent();return media_.clock;}
 const MediaTimelinePlayback& media_playback()const{return media_.clock;}
 MediaTimelineAudioSync& media_audio_sync(){return media_audio_sync_;}
 const MediaTimelineAudioSync& media_audio_sync()const{return media_audio_sync_;}
 bool update_media_audio(MediaAudioSink& sink){sync_dialogue_extent();return open_&&media_audio_sync_.update(media_.clock,sink);}
 std::unique_ptr<mtb::audio::MediaTimelineMixerSink> make_media_audio_sink(mtb::audio::AudioMixer& mixer,mtb::audio::MediaAudioClipResolver resolver,mtb::audio::AudioBus bus=mtb::audio::AudioBus::Music,float gain=1.0f){if(!open_)return {};return std::unique_ptr<mtb::audio::MediaTimelineMixerSink>(new mtb::audio::MediaTimelineMixerSink(mixer,std::move(resolver),bus,gain));}
 bool generate_audio_waveform(mtb::audio::AudioClipView clip,std::size_t buckets,std::vector<mtb::audio::WaveformPeak>& output)const{return open_&&mtb::audio::AudioWaveform::generate(clip,buckets,output);}
#ifdef _WIN32
 bool import_image_preview(IWICImagingFactory* factory,const wchar_t* path,std::uint64_t available_bytes,mtb::RgbaImage& output,std::uint64_t retained_bytes=0)const{if(!open_)return false;mtb::RgbaImage decoded;if(!mtb::load_image_bounded(factory,path,available_bytes,retained_bytes,decoded))return false;output=std::move(decoded);return true;}
 bool export_image_png(IWICImagingFactory* factory,const wchar_t* path,const mtb::RgbaImage& image)const{return open_&&mtb::save_png(factory,path,image);}
#endif
 MediaTimelineVideoSync& media_video_sync(){return media_video_sync_;}
 const MediaTimelineVideoSync& media_video_sync()const{return media_video_sync_;}
 bool update_media_video(MediaVideoSink& sink){sync_dialogue_extent();return open_&&media_video_sync_.update(media_.clock,sink);}
 MediaTimelineSubtitleSync& media_subtitle_sync(){return media_subtitle_sync_;}
 const MediaTimelineSubtitleSync& media_subtitle_sync()const{return media_subtitle_sync_;}
 bool update_media_subtitles(MediaSubtitleSink& sink){sync_dialogue_extent();return open_&&media_subtitle_sync_.update(media_.clock,sink);}
 MediaTimelineImageSync& media_image_sync(){return media_image_sync_;}
 const MediaTimelineImageSync& media_image_sync()const{return media_image_sync_;}
 bool update_media_images(MediaImageSink& sink){sync_dialogue_extent();return open_&&media_image_sync_.update(media_.clock,sink);}
 bool add_media_clip(const MediaTimelineClip& clip){return open_&&media_.clips.add(clip,assets_);}
 bool move_media_clip(std::uint64_t id,std::uint64_t start_ms){return open_&&media_.clips.move(id,start_ms,assets_);}
 bool trim_media_clip(std::uint64_t id,std::uint64_t start_ms,std::uint64_t source_in_ms,std::uint64_t duration_ms){return open_&&media_.clips.trim(id,start_ms,source_in_ms,duration_ms,assets_);}
 bool split_media_clip(std::uint64_t id,std::uint64_t split_at_ms,std::uint64_t right_clip_id){return open_&&media_.clips.split(id,split_at_ms,right_clip_id,assets_);}
 bool remove_media_clip(std::uint64_t id){return open_&&media_.clips.remove(id);}
 const mtb::stage::StageConfig& stage_config()const{return stage_config_;}
 bool restore_stage_config(const mtb::stage::StageConfig& config){if(!open_||!mtb::stage::valid_config(config))return false;stage_config_=config;return true;}
 // Editor-facing update. The stage editor imports layer images straight from
 // disk, so unlike set_stage_config this does not require catalog assets.
 bool update_stage_config(const mtb::stage::StageConfig& config){return restore_stage_config(config);}
 // Interactive stage objects (platforms, doors, hazards, pickups) and
 // checkpoints are saved with the project so a reopened stage keeps its state.
 const mtb::stage::InteractiveStage& stage_objects()const{return stage_objects_;}
 mtb::stage::InteractiveStage& stage_objects(){return stage_objects_;}
 const mtb::stage::StageCheckpointSystem& stage_checkpoints()const{return stage_checkpoints_;}
 mtb::stage::StageCheckpointSystem& stage_checkpoints(){return stage_checkpoints_;}
 bool restore_stage_state(const mtb::stage::InteractiveStage& objects,const mtb::stage::StageCheckpointSystem& checkpoints){
  if(!open_)return false;
  stage_objects_=objects;stage_checkpoints_=checkpoints;return true;
 }
 // Dialogue lines (text, timing, locale, optional voice asset), saved with
 // the project from file version 8 (with video scenes: version 9).
 const mtb::audio::DialogueTrack& dialogue()const{return dialogue_;}
 mtb::audio::DialogueTrack& dialogue(){return dialogue_;}
 mtb::stage::StageEditorRuntimeBridge& stage_runtime(){return stage_runtime_;}
 const mtb::stage::StageEditorRuntimeBridge& stage_runtime()const{return stage_runtime_;}
 bool load_stage_runtime(const std::filesystem::path& project_root,const std::vector<mtb::stage::StageTextureBinding>& textures){return open_&&stage_runtime_.load(stage_config_,project_root,assets_,setup_.engine,textures);}
 std::vector<mtb::sprites::RenderSprite> stage_render_commands(mtb::parallax::Position camera,double zoom,mtb::parallax::Position pivot={})const{return open_?stage_runtime_.render_commands(camera,zoom,pivot):std::vector<mtb::sprites::RenderSprite>{};}
 bool set_stage_config(const mtb::stage::StageConfig& config,const std::filesystem::path& project_root){
  if(!open_||!mtb::stage::valid_config_assets(config,project_root,assets_,setup_.engine))return false;
  stage_config_=config;return true;
 }
 AiPolicy& ai(){return ai_;}
 const AiPolicy& ai()const{return ai_;}

 bool create(const ProjectSetup& setup) {
  if(!engines_.validate(setup))return false;
  setup_=setup;
  if(!engines_.select(setup.engine))return false;
  generation_=next_generation();
  assets_=AssetCatalog{};
  character_animations_.clear();
  character_skeletons_.clear();
  stored_character_animations_.clear();
  audio_bindings_=AudioBindingCatalog{};
  media_.clips=MediaTimeline{};
  video_scenes_.clear();
  media_.clock.bind(&media_.clips);
  stage_config_=mtb::stage::StageConfig{};
  stage_runtime_.clear();
  stage_objects_=mtb::stage::InteractiveStage{};
  stage_checkpoints_=mtb::stage::StageCheckpointSystem{};
  dialogue_.clear();
  ai_=AiPolicy{};
  open_=true;
  return true;
 }
 bool select_engine(EngineId engine) {
  if(!open_)return false;
  const auto* descriptor=engines_.descriptor(engine);
  if(!descriptor)return false;
  ProjectSetup candidate=setup_;
  candidate.engine=engine;
  if(!descriptor->supports_physics_provider)
   candidate.physics=mtb::stage::PhysicsProvider::None;
  else if(candidate.physics==mtb::stage::PhysicsProvider::None)
   candidate.physics=mtb::stage::PhysicsProvider::MTBX;
  if(!engines_.validate(candidate)||!engines_.select(engine))return false;
  setup_=candidate;
  return true;
 }
 bool select_physics_provider(mtb::stage::PhysicsProvider provider) {
  if(!open_)return false;
  ProjectSetup candidate=setup_;
  candidate.physics=provider;
  if(!engines_.validate(candidate))return false;
  setup_=candidate;
  return true;
 }
 bool register_character_glb(const std::vector<unsigned char>& bytes,const AssetRecord& record){return open_&&record.engine==setup_.engine&&character_import_.register_glb(bytes,record,assets_);}
 bool add_character_animation(const mtb::sprites::CharacterAnimation& character){if(!open_||!character.binding.id||!character.binding.atlas||!character.binding.atlas->valid())return false;auto next=character_animations_;auto restored=character;const auto saved=stored_character_animations_.find(character.binding.id);if(saved!=stored_character_animations_.end()){if(!restored.controller.restore(saved->second.controller)||!restored.playback.restore(saved->second.playback))return false;}next.push_back(restored);if(!mtb::sprites::unique_character_ids(next))return false;character_animations_.swap(next);stored_character_animations_.erase(character.binding.id);return true;}
 bool remove_character_animation(std::uint64_t id){if(!open_||!id)return false;auto it=std::find_if(character_animations_.begin(),character_animations_.end(),[id](const auto& item){return item.binding.id==id;});if(it==character_animations_.end())return false;character_animations_.erase(it);character_skeletons_.erase(id);stored_character_animations_.erase(id);return true;}
 bool update_character_animations(double delta){return open_&&mtb::sprites::update_characters(character_animations_,delta);}
 const std::unordered_map<std::uint64_t,StoredCharacterAnimation>& stored_character_animations()const{return stored_character_animations_;}
 bool restore_stored_character_animation(std::uint64_t id,const mtb::sprites::AnimationControllerState& controller,const mtb::sprites::PlaybackState& playback){if(!open_||!id)return false;mtb::sprites::AnimationController c;mtb::sprites::Playback p;if(!c.restore(controller)||!p.restore(playback))return false;const auto active=std::find_if(character_animations_.begin(),character_animations_.end(),[id](const auto& item){return item.binding.id==id;});if(active!=character_animations_.end()){active->controller=c;active->playback=p;}else stored_character_animations_[id]={controller,playback};return true;}
 bool snapshot_character_animation(std::uint64_t id,mtb::sprites::AnimationControllerState& controller,mtb::sprites::PlaybackState& playback)const{if(!open_)return false;const auto it=std::find_if(character_animations_.begin(),character_animations_.end(),[id](const auto& item){return item.binding.id==id;});if(it==character_animations_.end())return false;controller=it->controller.snapshot();playback=it->playback.state();return true;}
 bool restore_character_animation(std::uint64_t id,const mtb::sprites::AnimationControllerState& controller,const mtb::sprites::PlaybackState& playback){if(!open_)return false;auto it=std::find_if(character_animations_.begin(),character_animations_.end(),[id](const auto& item){return item.binding.id==id;});if(it==character_animations_.end())return false;auto next_controller=it->controller;auto next_playback=it->playback;if(!next_controller.restore(controller)||!next_playback.restore(playback))return false;it->controller=next_controller;it->playback=next_playback;return true;}
 bool bind_character_animation(std::uint64_t character_id,std::uint64_t asset_id,mtb::sprites::CharacterAnimationSlot slot,const mtb::sprites::Atlas& atlas){if(!open_)return false;auto it=std::find_if(character_animations_.begin(),character_animations_.end(),[character_id](const auto& item){return item.binding.id==character_id;});if(it==character_animations_.end())return false;auto next=it->animations;if(!mtb::sprites::bind_imported_character_animation(assets_,setup_.engine,asset_id,slot,atlas,next))return false;it->animations=next;return true;}
 bool bind_character_texture(std::uint64_t asset_id,std::uint64_t scene_object_id,std::uint64_t texture_id,std::uint32_t width,std::uint32_t height,mtb::sprites::TextureBinding& output)const{return open_&&mtb::sprites::bind_imported_character_texture(assets_,setup_.engine,asset_id,scene_object_id,texture_id,width,height,output);}
 bool set_character_skeleton(std::uint64_t character_id,const std::vector<mtb::characters::Bone>& bones){if(!open_||!character_id)return false;const auto found=std::find_if(character_animations_.begin(),character_animations_.end(),[character_id](const auto& item){return item.binding.id==character_id;});if(found==character_animations_.end())return false;mtb::characters::Skeleton candidate;if(!candidate.assign(bones))return false;character_skeletons_[character_id]=std::move(candidate);return true;}
 const mtb::characters::Skeleton* character_skeleton(std::uint64_t character_id)const{const auto found=character_skeletons_.find(character_id);return open_&&found!=character_skeletons_.end()?&found->second:nullptr;}
 bool set_character_skin(std::uint64_t character_id,const mtb::characters::Skin& skin)const{const auto* skeleton=character_skeleton(character_id);return skeleton&&skeleton->valid_skin(skin);}
 bool apply_character_pose(std::uint64_t character_id,const std::vector<mtb::characters::Bone>& local_pose){if(!open_)return false;auto found=character_skeletons_.find(character_id);return found!=character_skeletons_.end()&&found->second.apply_local_pose(local_pose);}
 bool has_character_skeleton(std::uint64_t character_id)const{return character_skeleton(character_id)!=nullptr;}
 bool restore_character_skeleton(std::uint64_t character_id,const std::vector<mtb::characters::Bone>& bones){if(!open_||!character_id)return false;mtb::characters::Skeleton candidate;if(!candidate.assign(bones))return false;character_skeletons_[character_id]=std::move(candidate);return true;}
 const std::unordered_map<std::uint64_t,mtb::characters::Skeleton>& character_skeletons()const{return character_skeletons_;}
 const std::vector<mtb::sprites::CharacterAnimation>& character_animations()const{return character_animations_;}
 bool add_asset(const AssetRecord& asset) {
  if(!open_||asset.engine!=setup_.engine)return false;
  return assets_.add(asset);
 }
 bool configure_ai(AiProvider provider,bool enabled,bool online) {
  if(!open_||(!setup_.online_enabled&&online))return false;
  return ai_.configure(provider,enabled,online);
 }
};
} // namespace mtb::sim_make
