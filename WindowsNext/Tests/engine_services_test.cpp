#include "../Source/Core/engine_services.hpp"
int main(){
 using namespace mtb;
 EngineServices e;auto yes=[](){return true;};auto no=[](){return false;};auto stop=[]{};
 if(e.probe_graphics(settings::Graphics::DirectX12)!=Activation::Unregistered)return 1;
 if(!e.graphics().add(Backend::DirectX12,yes,yes,stop))return 2;
 if(e.probe_graphics(settings::Graphics::DirectX12)!=Activation::Active)return 3;
 if(!e.graphics().add(Backend::Vulkan,no,yes,stop))return 4;
 if(e.probe_graphics(settings::Graphics::Vulkan)!=Activation::Unavailable)return 5;
 if(e.select_graphics(settings::Graphics::DirectX12)!=Activation::Active)return 6;
 if(e.probe_graphics(settings::Graphics::DirectX12)!=Activation::AlreadyActive)return 7;
 if(!e.physics().add(Backend::MTBX2,yes,yes,stop))return 8;
 if(!e.rendering().add(Backend::MTBLSR,yes,yes,stop))return 9;
 if(e.select_physics(settings::Physics::MTBX2)!=Activation::Active||e.select_lsr()!=Activation::Active)return 10;
 return e.shutdown()?0:11;
}
