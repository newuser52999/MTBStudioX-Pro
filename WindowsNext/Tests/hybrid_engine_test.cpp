#include "../Source/Core/hybrid_engine.hpp"
int main(){
 using namespace mtb;
 hybrid::HybridEngine host;
 auto yes=[](){return true;};auto stop=[](){};
 for(auto b:{Backend::DirectX12,Backend::Vulkan,Backend::OpenGL})
  if(!host.services().graphics().add(b,yes,yes,stop))return 1;
 if(!host.services().rendering().add(Backend::MTBLSR,yes,yes,stop))return 2;
 for(auto b:{Backend::MTBX1,Backend::MTBX2,Backend::MTBX3,Backend::PhysX})
  if(!host.services().physics().add(b,yes,yes,stop))return 3;
 sim_make::ProjectSetup setup;setup.project_name="Hybrid Engine project";
 setup.engine=sim_make::EngineId::Platformer;setup.physics=stage::PhysicsProvider::MTBX;
 if(!host.create_project(setup)||!host.project().open())return 4;
 if(!host.select_specialist_engine(sim_make::EngineId::Fighting)||
    host.project().engines().selected()!=sim_make::EngineId::Fighting)return 5;
 settings::Preferences prefs;prefs.graphics=settings::Graphics::Vulkan;prefs.physics=settings::Physics::MTBX2;
 if(!host.configure(prefs)||!settings::valid(host.preferences()))return 6;
 if(host.start_graphics()!=Activation::Active)return 7;
 if(host.change_graphics(settings::Graphics::OpenGL)!=Activation::Active||
    host.services().graphics().current()!=Backend::OpenGL)return 18;
 if(host.change_graphics(settings::Graphics::Vulkan)!=Activation::Active||
    host.services().graphics().current()!=Backend::Vulkan)return 19;
 auto runtime_preferences=prefs;runtime_preferences.compute=settings::Compute::CPU;
 if(!host.update_preferences(runtime_preferences))return 20;
 if(host.start_renderer()!=Activation::Active)return 21;
 if(host.change_graphics(settings::Graphics::OpenGL)!=Activation::Busy)return 22;
 if(host.start_physics()!=Activation::Active||!host.physics_running()||!host.running())return 8;
 if(host.change_physics(settings::Physics::MTBX3)!=Activation::Active||
    host.services().physics().current()!=Backend::MTBX3)return 23;
 if(host.change_physics(settings::Physics::PhysX)!=Activation::Active||
    host.services().physics().current()!=Backend::PhysX||
    host.project().setup().physics!=stage::PhysicsProvider::PhysX)return 24;
 if(host.change_physics(settings::Physics::MTBX2)!=Activation::Active||
    host.services().physics().current()!=Backend::MTBX2)return 25;
 if(host.start_graphics()!=Activation::Invalid||host.start_renderer()!=Activation::Invalid||
    host.start_physics()!=Activation::Invalid)return 9;
 if(!host.shutdown()||host.running()||host.physics_running())return 10;

 hybrid::HybridEngine provider_check;
 provider_check.services().physics().add(Backend::MTBX1,yes,yes,stop);
 sim_make::ProjectSetup mtbx_project;mtbx_project.project_name="MTBX project";
 mtbx_project.engine=sim_make::EngineId::Platformer;mtbx_project.physics=stage::PhysicsProvider::MTBX;
 if(!provider_check.create_project(mtbx_project))return 11;
 settings::Preferences physx_preference;physx_preference.physics=settings::Physics::PhysX;
 if(!provider_check.configure(physx_preference)||provider_check.start_physics()!=Activation::Active)return 12;
 if(!provider_check.shutdown())return 13;

 hybrid::HybridEngine sim;
 sim.services().graphics().add(Backend::DirectX12,yes,yes,stop);
 sim.services().rendering().add(Backend::MTBLSR,yes,yes,stop);
 sim_make::ProjectSetup city;city.project_name="City";city.engine=sim_make::EngineId::TransportTycoon;
 city.physics=stage::PhysicsProvider::None;
 if(!sim.create_project(city)||sim.start_physics()!=Activation::Unavailable||
    sim.change_physics(settings::Physics::MTBX1)!=Activation::Unavailable)return 11;
 if(sim.start_graphics()!=Activation::Active||sim.start_renderer()!=Activation::Active)return 12;
 if(!sim.shutdown())return 13;
 settings::Preferences invalid;invalid.interval=99;
 if(sim.configure(invalid))return 17;
 return 0;
}
