#pragma once
#include "engine_services.hpp"
#include "hybrid_project_session.hpp"
#include "hybrid_asset_pipeline.hpp"
#include "hybrid_project_persistence.hpp"
#include "hybrid_project_files.hpp"
#include "hybrid_input_router.hpp"
#include "audio_service.hpp"
#include "audio_asset_importer.hpp"
#include "audio_event_router.hpp"
#include "audio_gameplay_events.hpp"
#include "voice_line_player.hpp"
#include "wav_decoder.hpp"
#include <filesystem>
#include <fstream>
#include <limits>
#include <istream>
#include <ostream>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <utility>

namespace mtb::hybrid {

// The single shared engine host. Specialist engines are project modes owned
// by this runtime; they do not create independent graphics/physics services.
class HybridEngine {
 EngineServices services_;
 sim_make::HybridProjectSession project_;
 AssetImportPipeline<std::vector<std::uint8_t>> asset_imports_;
 HybridInputRouter input_router_;
 std::array<PlayerActions,4> routed_inputs_{};
 audio::AudioService audio_;
 audio::AudioMixer audio_mixer_;
 audio::VoiceLinePlayer voice_lines_{&audio_mixer_};
 audio::DecodedWav voice_asset_{};
 audio::AudioEventRouter audio_events_{&audio_mixer_};
 audio::GameplayAudioEvents gameplay_audio_{&audio_events_};
 std::array<audio::DecodedWav,static_cast<std::size_t>(audio::SoundEvent::Count)> audio_assets_{};
 std::vector<float> audio_render_buffer_;
 std::filesystem::path audio_asset_root_;
 std::filesystem::path project_asset_root_;
 settings::Preferences preferences_{};
 bool graphics_started_=false;
 bool renderer_started_=false;
 bool physics_started_=false;

 static bool resolve_physics(sim_make::ProjectSetup const& setup,
                            settings::Physics requested,settings::Physics& resolved) {
  if(setup.physics==stage::PhysicsProvider::PhysX){resolved=settings::Physics::PhysX;return true;}
  if(setup.physics!=stage::PhysicsProvider::MTBX)return false;
  if(requested==settings::Physics::MTBX1||requested==settings::Physics::MTBX2||
     requested==settings::Physics::MTBX3)resolved=requested;
  else resolved=settings::Physics::MTBX1;
  return true;
 }
public:
 HybridEngine()=default;
 HybridEngine(const HybridEngine&)=delete;
 HybridEngine& operator=(const HybridEngine&)=delete;

 EngineServices& services(){return services_;}
 const EngineServices& services()const{return services_;}
 sim_make::HybridProjectSession& project(){return project_;}
 const sim_make::HybridProjectSession& project()const{return project_;}
 AssetImportPipeline<std::vector<std::uint8_t>>& asset_imports(){return asset_imports_;}
 const std::array<PlayerActions,4>& routed_inputs()const{return routed_inputs_;}
 void set_project_asset_root(const std::filesystem::path& root){if(!root.empty())project_asset_root_=root.lexically_normal();}
 const std::filesystem::path& project_asset_root()const{return project_asset_root_;}
 audio::AudioService& audio(){return audio_;}
 audio::AudioMixer& audio_mixer(){return audio_mixer_;}
 audio::AudioEventRouter& audio_events(){return audio_events_;}
 audio::GameplayAudioEvents& gameplay_audio(){return gameplay_audio_;}
 bool bind_voice_line(std::uint64_t asset_id,audio::AudioClipView clip,float gain=1.0f){
  return project_.open()&&voice_lines_.bind(project_.assets(),project_.setup().engine,asset_id,clip,gain);
 }
 bool load_voice_line_asset(std::uint64_t asset_id,const std::vector<std::uint8_t>& bytes,float gain=1.0f){
  if(!project_.open()||asset_imports_.busy()||!std::isfinite(gain)||gain<0||gain>4)return false;
  const auto* record=project_.assets().find(asset_id);
  if(!record||record->kind!=sim_make::AssetKind::Audio||record->state!=sim_make::AssetState::Imported)return false;
  auto imported=audio::AudioAssetImporter::import_bytes(record->relative_source,bytes);
  if(!imported||imported.asset.metadata.channels>2)return false;
  audio_mixer_.stop_all();voice_asset_=std::move(imported.asset.decoded);
  const auto& owned=voice_asset_;
  if(!voice_lines_.bind(project_.assets(),project_.setup().engine,asset_id,
    {owned.samples.data(),owned.samples.size()/owned.format.channels,owned.format.sample_rate,owned.format.channels},gain)){
    voice_asset_={};voice_lines_.clear();return false;
  }
  return true;
 }
 audio::AudioVoiceHandle play_voice_line(float gain_scale=1.0f,float pan=0.0f)const{
  return project_.open()?voice_lines_.speak(gain_scale,pan):audio::AudioVoiceHandle{};
 }
 bool stop_voice_line(audio::AudioVoiceHandle handle){return voice_lines_.stop(handle);}
 bool duplicate_project_asset(std::uint64_t asset_id,const std::string& logical_name,std::uint64_t& new_id){
  new_id=0;
  if(!project_.open()||asset_imports_.busy()||project_asset_root_.empty()||logical_name.empty()||logical_name.size()>128)return false;
  for(unsigned char c:logical_name)if(c<32||c==127)return false;
  const auto* original=project_.assets().find(asset_id);
  if(!original||original->state!=sim_make::AssetState::Imported)return false;
  std::uint64_t candidate=1;
  for(const auto& item:project_.assets().records())if(item.id>=candidate){if(item.id==std::numeric_limits<std::uint64_t>::max())return false;candidate=item.id+1;}
  const auto relative=std::filesystem::u8path(original->relative_source);
  if(relative.empty()||relative.is_absolute())return false;
  const auto source_rel=relative.lexically_normal();
  for(const auto& part:source_rel)if(part==".."||part==".")return false;
  const auto extension=source_rel.extension();
  const auto duplicate_rel=std::filesystem::path("Assets")/(std::string("duplicate_")+std::to_string(candidate)+extension.string());
  std::error_code ec;
  const auto root=std::filesystem::weakly_canonical(project_asset_root_,ec);if(ec)return false;
  const auto source=std::filesystem::weakly_canonical(root/source_rel,ec);if(ec)return false;
  auto root_it=root.begin(),source_it=source.begin();
  for(;root_it!=root.end()&&source_it!=source.end()&&*root_it==*source_it;++root_it,++source_it){}
  if(root_it!=root.end()||source_it==source.end()||!std::filesystem::is_regular_file(source,ec)||ec)return false;
  const auto destination=root/duplicate_rel;
  if(std::filesystem::exists(destination,ec)||ec)return false;
  const auto size=std::filesystem::file_size(source,ec);if(ec||size>128ull*1024ull*1024ull)return false;
  std::filesystem::create_directories(destination.parent_path(),ec);if(ec)return false;
  if(!std::filesystem::copy_file(source,destination,std::filesystem::copy_options::none,ec)||ec)return false;
  sim_make::AssetRecord copy=*original;copy.id=candidate;copy.logical_name=logical_name;
  copy.relative_source=duplicate_rel.generic_string();
  if(!project_.assets().add(copy)){std::filesystem::remove(destination,ec);return false;}
  new_id=candidate;return true;
 }
 bool rename_project_asset(std::uint64_t asset_id,const std::string& logical_name){
  if(!project_.open()||asset_imports_.busy()||logical_name.empty()||logical_name.size()>128)return false;
  for(unsigned char c:logical_name)if(c<32||c==127)return false;
  const auto* current=project_.assets().find(asset_id);if(!current||current->state==sim_make::AssetState::Pending)return false;
  const auto relative=current->relative_source;
  return project_.assets().rename(asset_id,logical_name,relative);
 }
 bool remove_project_asset(std::uint64_t asset_id){
  if(!project_.open()||asset_imports_.busy())return false;
  const auto* asset=project_.assets().find(asset_id);
  if(!asset||asset->state==sim_make::AssetState::Pending)return false;
  for(const auto& binding:project_.audio_bindings().records())if(binding.asset_id==asset_id)return false;
  if(project_asset_root_.empty())return false;
  const auto relative=std::filesystem::u8path(asset->relative_source);
  if(relative.empty()||relative.is_absolute())return false;
  const auto normalized=relative.lexically_normal();
  for(const auto& part:normalized)if(part==".."||part==".")return false;
  std::error_code ec;
  const auto root=std::filesystem::weakly_canonical(project_asset_root_,ec);if(ec)return false;
  const auto file=std::filesystem::weakly_canonical(root/normalized,ec);if(ec)return false;
  auto root_it=root.begin(),file_it=file.begin();
  for(;root_it!=root.end()&&file_it!=file.end()&&*root_it==*file_it;++root_it,++file_it){}
  if(root_it!=root.end()||file_it==file.end()||!std::filesystem::is_regular_file(file,ec)||ec)return false;
  if(asset->kind==sim_make::AssetKind::Audio){audio_mixer_.stop_all();voice_lines_.clear();voice_asset_={};}
  if(!std::filesystem::remove(file,ec)||ec)return false;
  return project_.assets().remove(asset_id);
 }
 bool load_sound_event(audio::SpecialistAudioEngine engine,audio::SoundEvent event,const std::vector<std::uint8_t>& bytes,float gain=1.0f){
  const auto index=static_cast<std::size_t>(event);
  if(index>=audio_assets_.size())return false;
  audio::DecodedWav decoded;
  if(!audio::decode_wav(bytes,decoded)||decoded.format.channels>2)return false;
  audio_mixer_.stop_all(); // Sound clip views point into the owned decoded asset buffers.
  audio_assets_[index]=std::move(decoded);
  const auto& asset=audio_assets_[index];
  return audio_events_.bind(engine,event,{asset.samples.data(),asset.samples.size()/asset.format.channels,asset.format.sample_rate,asset.format.channels},gain);
 }
 bool import_sound_event(audio::SpecialistAudioEngine engine,audio::SoundEvent event,
                         const std::vector<std::uint8_t>& bytes,const std::filesystem::path& asset_root,
                         const std::string& relative_source,const std::string& logical_name,
                         std::uint64_t asset_id,float gain=1.0f){
  if(!project_.open()||asset_root.empty()||bytes.empty()||bytes.size()>128ull*1024ull*1024ull||
     !std::isfinite(gain)||gain<0||gain>4)return false;
  std::error_code root_error;
  const auto normalized_asset_root=std::filesystem::absolute(asset_root,root_error).lexically_normal();
  if(root_error)return false;
  if(!project_asset_root_.empty()){
   const auto existing_root=std::filesystem::absolute(project_asset_root_,root_error).lexically_normal();
   if(root_error||existing_root!=normalized_asset_root)return false;
  }else project_asset_root_=normalized_asset_root;
  const auto event_index=static_cast<std::size_t>(event);
  const auto engine_index=static_cast<std::uint8_t>(engine);
  if(event_index>=audio_assets_.size()||engine_index>4||
     (engine_index!=4&&engine_index!=static_cast<std::uint8_t>(project_.setup().engine)))return false;
  auto imported=audio::AudioAssetImporter::import_bytes(relative_source,bytes);
  if(!imported||imported.asset.metadata.channels>2)return false;
  audio::DecodedWav decoded=std::move(imported.asset.decoded);
  char hash_text[32]{};
  std::snprintf(hash_text,sizeof(hash_text),"fnv1a64:%016llx",
    static_cast<unsigned long long>(imported.asset.metadata.content_hash));
  sim_make::AssetRecord record{asset_id,project_.setup().engine,sim_make::AssetKind::Audio,
    logical_name,relative_source,hash_text,sim_make::AssetState::Imported};
  sim_make::AssetCatalog validator;
  if(!validator.add(record)||project_.assets().find(asset_id))return false;
  const auto destination=asset_root/std::filesystem::path(relative_source);
  std::error_code ec;
  std::filesystem::create_directories(destination.parent_path(),ec);
  if(ec)return false;
  {
   std::ofstream out(destination,std::ios::binary|std::ios::trunc);
   if(!out)return false;
   out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
   out.flush();if(!out){out.close();std::filesystem::remove(destination,ec);return false;}
  }
  if(!project_.assets().add(record)){std::filesystem::remove(destination,ec);return false;}
  const sim_make::AudioAssetBinding binding{engine_index,static_cast<std::uint8_t>(event_index),asset_id,gain};
  if(!project_.audio_bindings().bind(binding,project_.assets())){
   project_.assets().remove(asset_id);std::filesystem::remove(destination,ec);return false;
  }
  audio_mixer_.stop_all();
  audio_assets_[event_index]=std::move(decoded);
  const auto& owned=audio_assets_[event_index];
  if(!audio_events_.bind(engine,event,{owned.samples.data(),owned.samples.size()/owned.format.channels,
                                      owned.format.sample_rate,owned.format.channels},gain))return false;
  audio_asset_root_=asset_root;
  return true;
 }
 bool restore_audio_bindings(const std::filesystem::path& asset_root){
  if(!project_.open()||asset_root.empty())return false;
  audio_mixer_.stop_all();audio_events_.clear();audio_assets_={};
  for(const auto& binding:project_.audio_bindings().records()){
   const auto* record=project_.assets().find(binding.asset_id);
   if(!record||record->kind!=sim_make::AssetKind::Audio)return false;
   const auto path=asset_root/std::filesystem::path(record->relative_source);
   std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return false;
   const auto length=in.tellg();
   if(length<12||length>static_cast<std::streamoff>(128ull*1024ull*1024ull))return false;
   std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));in.seekg(0);
   if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))return false;
   auto imported=audio::AudioAssetImporter::import_bytes(record->relative_source,bytes);
   if(!imported||imported.asset.metadata.channels>2)return false;
   char hash_text[32]{};
   std::snprintf(hash_text,sizeof(hash_text),"fnv1a64:%016llx",
     static_cast<unsigned long long>(imported.asset.metadata.content_hash));
   if(!record->content_hash.empty()&&record->content_hash!=hash_text)return false;
   audio::DecodedWav decoded=std::move(imported.asset.decoded);
   const auto index=static_cast<std::size_t>(binding.event);
   if(index>=audio_assets_.size())return false;
   audio_assets_[index]=std::move(decoded);
   const auto& owned=audio_assets_[index];
   if(!audio_events_.bind(static_cast<audio::SpecialistAudioEngine>(binding.engine),
      static_cast<audio::SoundEvent>(binding.event),
      {owned.samples.data(),owned.samples.size()/owned.format.channels,owned.format.sample_rate,owned.format.channels},
      binding.gain))return false;
  }
  audio_asset_root_=asset_root;
  return true;
 }
 audio::AudioVoiceHandle play_sound_event(audio::SpecialistAudioEngine engine,audio::SoundEvent event,float gain=1.0f,float pan=0.0f){
  return audio_events_.trigger(engine,event,gain,pan);
 }
 bool configure_audio_output(const std::string& id,const audio::AudioFormat& format){
  if(!audio_.configure(id,format))return false;
  try{audio_render_buffer_.assign(std::size_t(format.frames_per_buffer)*format.channels,0.0f);}
  catch(...){audio_.stop();audio_render_buffer_.clear();return false;}
  return true;
 }
 bool start_audio(){return audio_.start();}
 void stop_audio(){audio_.stop();audio_mixer_.stop_all();}
 bool render_audio_block(){
  if(audio_.status()!=audio::AudioStatus::Running||audio_render_buffer_.empty())return false;
  const auto& format=audio_.format();
  if(!audio_mixer_.mix(audio_render_buffer_.data(),format.frames_per_buffer,format.sample_rate,format.channels))return false;
  return audio_.submit(audio_render_buffer_.data(),format.frames_per_buffer);
 }
 bool mix_audio(float* output,std::size_t frames,unsigned sample_rate,unsigned channels){return audio_mixer_.mix(output,frames,sample_rate,channels);}
 const audio::AudioService& audio()const{return audio_;}
 void set_audio_backend(audio::AudioBackend* backend){audio_.set_backend(backend);}
 bool decode_audio_asset(const std::vector<std::uint8_t>& bytes,audio::DecodedWav& decoded)const{return audio::decode_wav(bytes,decoded);}

 bool update_inputs(const std::array<input::GamepadState,4>& states){
  routed_inputs_={};
  if(!project_.open())return false;
  return input_router_.route(project_.setup().engine,project_.setup().local_players,states,routed_inputs_);
 }
 bool configure_input(const HybridInputMap& map){return input_router_.configure(map);}
 bool save_project(std::ostream& out)const {
  if(asset_imports_.busy())return false;
  return sim_make::save_project(out,project_);
 }
 bool load_project(std::istream& in) {
  if(asset_imports_.busy()||!sim_make::load_project(in,project_))return false;
  voice_lines_.clear();voice_asset_={};
  audio_mixer_.stop_all();audio_events_.clear();audio_assets_={};audio_asset_root_.clear();
  return true;
 }
 bool save_project_file(const std::filesystem::path& path,unsigned backups=3)const {
  if(asset_imports_.busy()||path.empty()||!project_.open())return false;
  std::error_code ec;
  const auto target_root=path.parent_path().empty()?std::filesystem::current_path():path.parent_path();
  const auto source_root=project_asset_root_.empty()?target_root:project_asset_root_;
  for(const auto& record:project_.assets().records()){
   if(record.state!=sim_make::AssetState::Imported)continue;
   const auto relative=std::filesystem::u8path(record.relative_source);
   if(relative.empty()||relative.is_absolute())return false;
   const auto normalized=relative.lexically_normal();
   for(const auto& part:normalized)if(part==".."||part==".")return false;
   const auto source=(source_root/normalized).lexically_normal();
   const auto target=(target_root/normalized).lexically_normal();
   if(source==target)continue;
   if(!std::filesystem::exists(source,ec)||ec||!std::filesystem::is_regular_file(source,ec)||ec)return false;
   const auto size=std::filesystem::file_size(source,ec);
   if(ec||size>128ull*1024ull*1024ull)return false;
   std::filesystem::create_directories(target.parent_path(),ec);if(ec)return false;
   std::filesystem::copy_file(source,target,std::filesystem::copy_options::overwrite_existing,ec);
   if(ec)return false;
  }
  if(!sim_make::save_project_file(path,project_,backups))return false;
  return true;
 }
 bool load_project_file(const std::filesystem::path& path,
                        std::uintmax_t max_bytes=64ull*1024ull*1024ull) {
  if(asset_imports_.busy())return false;
  if(!sim_make::load_project_file(path,project_,max_bytes))return false;
  voice_lines_.clear();voice_asset_={};
  const auto root=path.parent_path().empty()?std::filesystem::current_path():path.parent_path();
  project_asset_root_=root.lexically_normal();audio_asset_root_=project_asset_root_;
  for(const auto& record:project_.assets().records()){
   if(record.state!=sim_make::AssetState::Imported)continue;
   const auto relative=std::filesystem::u8path(record.relative_source);
   if(relative.empty()||relative.is_absolute())return false;
   const auto normalized=relative.lexically_normal();
   for(const auto& part:normalized)if(part==".."||part==".")return false;
   const auto asset_path=(project_asset_root_/normalized).lexically_normal();
   std::error_code ec;
   if(!std::filesystem::is_regular_file(asset_path,ec)||ec)return false;
   const auto size=std::filesystem::file_size(asset_path,ec);
   if(ec||size>128ull*1024ull*1024ull)return false;
   if(record.content_hash.rfind("fnv1a64:",0)==0){
    std::ifstream in(asset_path,std::ios::binary);if(!in)return false;
    std::uint64_t hash=14695981039346656037ull;char chunk[65536];
    while(in){in.read(chunk,sizeof(chunk));const auto count=in.gcount();for(std::streamsize i=0;i<count;++i){hash^=static_cast<unsigned char>(chunk[i]);hash*=1099511628211ull;}}
    if(!in.eof())return false;
    char expected[32]{};std::snprintf(expected,sizeof(expected),"fnv1a64:%016llx",static_cast<unsigned long long>(hash));
    if(record.content_hash!=expected)return false;
   }
  }
  return restore_audio_bindings(root);
 }
 const settings::Preferences& preferences()const{return preferences_;}
 bool running()const{return graphics_started_;}
 bool physics_running()const{return physics_started_;}

 bool create_project(const sim_make::ProjectSetup& setup) {
  if(asset_imports_.busy()||!project_.create(setup))return false;
  voice_lines_.clear();
  audio_mixer_.stop_all();audio_events_.clear();audio_assets_={};audio_asset_root_.clear();
  return true;
 }
 bool select_specialist_engine(sim_make::EngineId id) {
  if(!project_.open()||asset_imports_.busy())return false;
  if(!project_.select_engine(id))return false;
  voice_lines_.clear();return true;
 }
 bool configure(const settings::Preferences& prefs) {
  if(running()||!settings::valid(prefs))return false;
  if(project_.open()&&!prefs.online&&project_.setup().online_enabled)return false;
  preferences_=prefs;
  return true;
 }
 Activation start_graphics() {
  if(!project_.open()||graphics_started_)return Activation::Invalid;
  const auto result=services_.select_graphics(preferences_.graphics);
  graphics_started_=result==Activation::Active||result==Activation::AlreadyActive;
  return result;
 }
 Activation start_renderer() {
  if(!graphics_started_||renderer_started_)return Activation::Invalid;
  const auto result=services_.select_lsr();
  renderer_started_=result==Activation::Active||result==Activation::AlreadyActive;
  return result;
 }
 Activation change_graphics(settings::Graphics graphics) {
  if(!project_.open())return Activation::Invalid;
  if(renderer_started_)return Activation::Busy;
  const auto available=services_.probe_graphics(graphics);
  if(available==Activation::AlreadyActive){preferences_.graphics=graphics;return available;}
  if(available!=Activation::Active)return available;
  const auto previous=preferences_.graphics;
  const bool was_started=graphics_started_;
  if(was_started&&!services_.graphics().deactivate())return Activation::Failed;
  graphics_started_=false;
  preferences_.graphics=graphics;
  const auto result=start_graphics();
  if(result==Activation::Active||result==Activation::AlreadyActive)return result;
  preferences_.graphics=previous;
  if(was_started){
   const auto restored=start_graphics();
   if(restored!=Activation::Active&&restored!=Activation::AlreadyActive)return Activation::Failed;
  }
  return result;
 }
 bool update_preferences(const settings::Preferences& prefs) {
  if(!settings::valid(prefs)||prefs.graphics!=preferences_.graphics)return false;
  if(project_.open()&&!prefs.online&&project_.setup().online_enabled)return false;
  preferences_=prefs;
  return true;
 }
 Activation change_physics(settings::Physics physics) {
  if(!project_.open())return Activation::Invalid;
  const auto* descriptor=project_.engines().descriptor(project_.setup().engine);
  if(!descriptor||!descriptor->supports_physics_provider)return Activation::Unavailable;
  const auto available=services_.probe_physics(physics);
  if(available==Activation::AlreadyActive){preferences_.physics=physics;return available;}
  if(available!=Activation::Active)return available;
  const auto previous_setup=project_.setup();
  const auto previous_preference=preferences_.physics;
  const auto provider=physics==settings::Physics::PhysX?stage::PhysicsProvider::PhysX:stage::PhysicsProvider::MTBX;
  if(!project_.select_physics_provider(provider))return Activation::Unavailable;
  const bool was_started=physics_started_;
  if(was_started&&!services_.physics().deactivate()){
   project_.select_physics_provider(previous_setup.physics);
   return Activation::Failed;
  }
  physics_started_=false;
  preferences_.physics=physics;
  const auto result=start_physics();
  if(result==Activation::Active||result==Activation::AlreadyActive)return result;
  preferences_.physics=previous_preference;
  project_.select_physics_provider(previous_setup.physics);
  if(was_started){
   const auto restored=start_physics();
   if(restored!=Activation::Active&&restored!=Activation::AlreadyActive)return Activation::Failed;
  }
  return result;
 }
 Activation start_physics() {
  if(!project_.open()||physics_started_)return Activation::Invalid;
  const auto& setup=project_.setup();
  settings::Physics selected{};
  if(!resolve_physics(setup,preferences_.physics,selected))return Activation::Unavailable;
  const auto result=services_.select_physics(selected);
  physics_started_=result==Activation::Active||result==Activation::AlreadyActive;
  return result;
 }
 bool shutdown() {
  audio_.stop();
  const bool ok=services_.shutdown();
  graphics_started_=renderer_started_=physics_started_=false;
  return ok;
 }
};
} // namespace mtb::hybrid
