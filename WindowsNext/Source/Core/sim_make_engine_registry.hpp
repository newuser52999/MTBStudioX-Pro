#pragma once
#include "stage_physics_provider.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace mtb::sim_make {
// Keep the legacy serialized value while exposing the product's current name.
enum class EngineId : std::uint8_t {
 Fighting, Platformer, SurvivalHorror, TransportTycoon,
 // Appended so every value already saved in project files keeps its meaning.
 Fps,
 SimMake = TransportTycoon
};
// The highest engine value a project file may hold.
inline constexpr EngineId last_engine=EngineId::Fps;
static_assert(static_cast<std::uint8_t>(EngineId::SimMake)==
              static_cast<std::uint8_t>(EngineId::TransportTycoon),
              "SIM MAKE must retain the legacy project-file engine value");
enum class WorldDimension : std::uint8_t { TwoD, TwoPointFiveD, ThreeD };
struct EngineDescriptor {
 EngineId id;
 const char* display_name;
 const char* summary;
 unsigned max_local_players;
 bool supports_physics_provider;
 bool supports_stage_editor;
};
inline constexpr std::array<EngineDescriptor,5> engines{{
 {EngineId::Fighting,"Fighting / Beat-'em-up","Combat, team elimination, moves and interactive finishers",4,true,true},
 {EngineId::Platformer,"Platformer / Metroidvania","Traversal, abilities, puzzles and connected worlds",1,true,true},
 {EngineId::SurvivalHorror,"Survival Horror","Exploration, cameras, inventory, puzzles and survival",1,true,true},
 {EngineId::TransportTycoon,"SIM MAKE","City building, transport networks and urban simulation",1,false,true},
 // One local player until the split-screen roster has a host; no stage editor yet.
 {EngineId::Fps,"First-Person Shooter","First-person movement, objectives, sentries and checkpoints",1,true,false}
}};
static_assert(static_cast<std::size_t>(last_engine)+1==engines.size(),
              "engines must list every EngineId in value order");
struct ProjectSetup {
 std::string project_name;
 EngineId engine=EngineId::Platformer;
 WorldDimension dimension=WorldDimension::TwoD;
 mtb::stage::PhysicsProvider physics=mtb::stage::PhysicsProvider::MTBX;
 bool offline_first=true;
 bool online_enabled=false;
 unsigned local_players=1;
};
class EngineRegistry {
 EngineId selected_=EngineId::Platformer;
 static const EngineDescriptor* find(EngineId id) {
  for(const auto& item:engines)if(item.id==id)return &item;
  return nullptr;
 }
public:
 const EngineDescriptor* descriptor(EngineId id)const{return find(id);}
 EngineId selected()const{return selected_;}
 bool select(EngineId id){if(!find(id))return false;selected_=id;return true;}
 bool validate(const ProjectSetup& project)const {
  const auto* engine=find(project.engine);
  if(!engine||project.project_name.empty()||project.project_name.size()>128||
     static_cast<unsigned>(project.dimension)>static_cast<unsigned>(WorldDimension::ThreeD)||
     project.local_players==0||project.local_players>engine->max_local_players||
     static_cast<unsigned>(project.physics)>static_cast<unsigned>(mtb::stage::PhysicsProvider::External))return false;
  if(project.physics!=mtb::stage::PhysicsProvider::None&&!engine->supports_physics_provider)return false;
  return true;
 }
 bool create_project(const ProjectSetup& project) {
  if(!validate(project))return false;
  selected_=project.engine;return true;
 }
};
} // namespace mtb::sim_make
