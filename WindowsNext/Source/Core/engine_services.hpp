#pragma once
#include "backend_registry.hpp"
#include "settings.hpp"
namespace mtb {
class EngineServices {
 Registry graphics_,rendering_,physics_;
public:
 EngineServices()=default;
 EngineServices(const EngineServices&)=delete;
 EngineServices& operator=(const EngineServices&)=delete;
 Registry& graphics(){return graphics_;}
 Registry& rendering(){return rendering_;}
 Registry& physics(){return physics_;}
 Activation probe_graphics(settings::Graphics g)const{
 switch(g){case settings::Graphics::DirectX12:return graphics_.probe(Backend::DirectX12);case settings::Graphics::Vulkan:return graphics_.probe(Backend::Vulkan);case settings::Graphics::OpenGL:return graphics_.probe(Backend::OpenGL);}return Activation::Invalid;}
 Activation select_graphics(settings::Graphics g){
 switch(g){case settings::Graphics::DirectX12:return graphics_.activate(Backend::DirectX12);case settings::Graphics::Vulkan:return graphics_.activate(Backend::Vulkan);case settings::Graphics::OpenGL:return graphics_.activate(Backend::OpenGL);}return Activation::Invalid;}
 Activation probe_physics(settings::Physics p)const{
 switch(p){case settings::Physics::MTBX1:return physics_.probe(Backend::MTBX1);case settings::Physics::MTBX2:return physics_.probe(Backend::MTBX2);case settings::Physics::MTBX3:return physics_.probe(Backend::MTBX3);case settings::Physics::PhysX:return physics_.probe(Backend::PhysX);}return Activation::Invalid;}
 Activation select_physics(settings::Physics p){
 switch(p){case settings::Physics::MTBX1:return physics_.activate(Backend::MTBX1);case settings::Physics::MTBX2:return physics_.activate(Backend::MTBX2);case settings::Physics::MTBX3:return physics_.activate(Backend::MTBX3);case settings::Physics::PhysX:return physics_.activate(Backend::PhysX);}return Activation::Invalid;}
 Activation select_lsr(){return rendering_.activate(Backend::MTBLSR);}
 bool shutdown(){bool p=physics_.deactivate();bool r=rendering_.deactivate();bool g=graphics_.deactivate();return p&&r&&g;}
};
}
