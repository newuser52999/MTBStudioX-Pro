#include "../Source/Core/sim_make_engine_registry.hpp"
int main(){
 using namespace mtb::sim_make;
 EngineRegistry registry;
 static_assert(static_cast<std::uint8_t>(EngineId::SimMake)==
               static_cast<std::uint8_t>(EngineId::TransportTycoon));
 if(!registry.descriptor(EngineId::SimMake))return 8;
 if(engines.size()!=5||!registry.descriptor(EngineId::Fighting)||
    !registry.descriptor(EngineId::Platformer)||!registry.descriptor(EngineId::SurvivalHorror)||
    !registry.descriptor(EngineId::TransportTycoon))return 1;
 ProjectSetup project;project.project_name="My Platformer";project.engine=EngineId::Platformer;
 if(!registry.create_project(project)||registry.selected()!=EngineId::Platformer)return 2;
 project.engine=EngineId::Fighting;project.local_players=4;
 if(!registry.validate(project)||!registry.create_project(project))return 3;
 project.engine=EngineId::TransportTycoon;project.local_players=1;project.physics=mtb::stage::PhysicsProvider::MTBX;
 if(registry.validate(project))return 4;
 project.physics=mtb::stage::PhysicsProvider::None;
 if(!registry.validate(project)||!registry.select(EngineId::TransportTycoon))return 5;
 project.engine=EngineId::SurvivalHorror;project.local_players=2;
 if(registry.validate(project))return 6;
 // FPS Engine: value 4, physics allowed, one local player until split-screen has a host.
 if(static_cast<int>(EngineId::Fps)!=4||last_engine!=EngineId::Fps||!registry.descriptor(EngineId::Fps))return 9;
 project.engine=EngineId::Fps;project.local_players=1;project.physics=mtb::stage::PhysicsProvider::MTBX;
 if(!registry.validate(project)||!registry.create_project(project)||registry.selected()!=EngineId::Fps)return 10;
 project.local_players=2;
 if(registry.validate(project))return 11;
 project.engine=EngineId::SurvivalHorror;
 project.local_players=1;project.project_name.clear();
 if(registry.validate(project)||registry.select(static_cast<EngineId>(99)))return 7;
 return 0;
}
