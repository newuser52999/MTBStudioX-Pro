#include "../Source/Core/backend_registry.hpp"
int main(){
 using namespace mtb;
 Registry r;
 int starts=0,stops=0;
 if(r.activate(Backend::MTBX1)!=Activation::Unregistered)return 1;
 if(!r.add(Backend::MTBX1,[]{return true;},[&]{++starts;return true;},[&]{++stops;}))return 2;
 if(r.add(Backend::MTBX1,[]{return true;},[]{return true;},[]{}))return 3;
 if(r.activate(Backend::MTBX1)!=Activation::Active||r.activate(Backend::MTBX1)!=Activation::AlreadyActive||r.activate(Backend::PhysX)!=Activation::Busy)return 4;
 if(!r.deactivate()||starts!=1||stops!=1)return 5;
 if(r.current()!=Backend::Count)return 6;
 if(r.activate(Backend::MTBX1)!=Activation::Active||!r.deactivate()||starts!=2||stops!=2)return 7;
 if(!r.add(Backend::DirectX12,[]{return true;},[]{return false;},[]{}))return 8;
 if(r.add(Backend::DirectX12,[]{return false;},[]{return true;},[]{}))return 9;
 if(r.activate(Backend::DirectX12)!=Activation::Failed||r.current()!=Backend::Count)return 10;
 if(!r.add(Backend::Vulkan,[]{return false;},[]{return true;},[]{}))return 11;
 if(r.activate(Backend::Vulkan)!=Activation::Unavailable||r.current()!=Backend::Count)return 12;
 int attempts=0;
 if(!r.add(Backend::OpenGL,[]{return true;},[]{return true;},[&]{if(++attempts==1)throw 1;}))return 13;
 if(r.activate(Backend::OpenGL)!=Activation::Active)return 14;
 if(r.deactivate()||r.current()!=Backend::OpenGL)return 15;
 if(!r.deactivate()||r.current()!=Backend::Count)return 16;
 if(r.activate(Backend::Count)!=Activation::Invalid)return 17;
 return 0;
}
