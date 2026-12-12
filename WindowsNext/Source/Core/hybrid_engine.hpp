#pragma once
#include "engine_services.hpp"
#include "hybrid_project_session.hpp"
#include "hybrid_asset_pipeline.hpp"
#include "hybrid_project_persistence.hpp"
#include "hybrid_project_files.hpp"
#include "hybrid_input_router.hpp"
#include "audio_service.hpp"
#include "audio_event_router.hpp"
#include "audio_gameplay_events.hpp"
#include "wav_decoder.hpp"
#include <filesystem>
#include <istream>
#include <ostream>
#include <cstdint>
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
 audio::AudioEventRouter audio_events_{&audio_mixer_};
 audio::GameplayAudioEvents gameplay_audio_{&audio_events_};
 std::array<audio::DecodedWav,static_cast<std::size_t>(audio::SoundEvent::Count)> audio_assets_{};
 std::vector<float> audio_render_buffer_;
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
 audio::AudioService& audio(){return audio_;}
 audio::AudioMixer& audio_mixer(){return audio_mixer_;}
 audio::AudioEventRouter& audio_events(){return audio_events_;}
 audio::GameplayAudioEvents& gameplay_audio(){return gameplay_audio_;}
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
  if(asset_imports_.busy())return false;
  return sim_make::load_project(in,project_);
 }
 bool save_project_file(const std::filesystem::path& path,unsigned backups=3)const {
  if(asset_imports_.busy())return false;
  return sim_make::save_project_file(path,project_,backups);
 }
 bool load_project_file(const std::filesystem::path& path,
                        std::uintmax_t max_bytes=64ull*1024ull*1024ull) {
  if(asset_imports_.busy())return false;
  return sim_make::load_project_file(path,project_,max_bytes);
 }
 const settings::Preferences& preferences()const{return preferences_;}
 bool running()const{return graphics_started_;}
 bool physics_running()const{return physics_started_;}

 bool create_project(const sim_make::ProjectSetup& setup) {
  if(asset_imports_.busy())return false;
  return project_.create(setup);
 }
 bool select_specialist_engine(sim_make::EngineId id) {
  if(!project_.open()||asset_imports_.busy())return false;
  return project_.select_engine(id);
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
  if(graphics_started_){
   if(!services_.graphics().deactivate())return Activation::Failed;
   graphics_started_=false;
  }
  preferences_.graphics=graphics;
  return start_graphics();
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
