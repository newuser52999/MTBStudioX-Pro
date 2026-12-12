#pragma once
#include "engine_services.hpp"
#include "hybrid_project_session.hpp"
#include "hybrid_asset_pipeline.hpp"
#include "hybrid_project_persistence.hpp"
#include "hybrid_project_files.hpp"
#include <filesystem>
#include <istream>
#include <ostream>
#include <cstdint>
#include <vector>

namespace mtb::hybrid {

// The single shared engine host. Specialist engines are project modes owned
// by this runtime; they do not create independent graphics/physics services.
class HybridEngine {
 EngineServices services_;
 sim_make::HybridProjectSession project_;
 AssetImportPipeline<std::vector<std::uint8_t>> asset_imports_;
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
  const bool ok=services_.shutdown();
  graphics_started_=renderer_started_=physics_started_=false;
  return ok;
 }
};
} // namespace mtb::hybrid
