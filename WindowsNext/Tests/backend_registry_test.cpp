#include "../Source/Core/backend_registry.hpp"
int main(){using namespace mtb;Registry r;int starts=0,stops=0;if(r.activate(Backend::MTBX1)!=Activation::Unregistered)return 1;if(!r.add(Backend::MTBX1,[]{return true;},[&]{++starts;return true;},[&]{++stops;}))return 2;if(r.activate(Backend::MTBX1)!=Activation::Active||r.activate(Backend::MTBX1)!=Activation::AlreadyActive||r.activate(Backend::PhysX)!=Activation::Busy)return 3;if(!r.deactivate()||starts!=1||stops!=1)return 4;if(r.current()!=Backend::Count)return 5;
if(r.activate(Backend::MTBX1)!=Activation::Active||!r.deactivate()||starts!=2||stops!=2)return 6;
if(!r.add(Backend::DirectX12,[]{return true;},[]{return false;},[]{}))return 7;
if(r.activate(Backend::DirectX12)!=Activation::Failed||r.current()!=Backend::Count)return 8;
if(!r.add(Backend::Vulkan,[]{return false;},[]{return true;},[]{}))return 9;
if(r.activate(Backend::Vulkan)!=Activation::Unavailable||r.current()!=Backend::Count)return 10;
int attempts=0;
if(!r.add(Backend::DirectX12,[]{return true;},[]{return true;},[&]{if(++attempts==1)throw 1;}))return 11;
if(r.activate(Backend::DirectX12)!=Activation::Active)return 12;
if(r.deactivate()||r.current()!=Backend::DirectX12)return 13;
if(!r.deactivate()||r.current()!=Backend::Count)return 14;
if(r.activate(Backend::Count)!=Activation::Invalid)return 15;
return 0;}
