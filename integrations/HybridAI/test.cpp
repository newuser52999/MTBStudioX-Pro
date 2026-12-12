#include "provider_selector.hpp"
#include <cassert>
using namespace mtb::ai;
int main(){using P=Provider; std::vector<Capability> c={{P::LocalNpu,true,true,true},{P::LocalGpu,true,true,true},{P::LocalCpu,true,true,true},{P::Claude,true,true,true}}; assert(select(c)==P::LocalNpu); c[0].ready=false; assert(select(c)==P::LocalGpu); c[1].supports_task=false; assert(select(c)==P::LocalCpu); assert(select(c,{},P::Claude)==P::LocalCpu); assert(select(c,{true,true,true},P::Claude)==P::Claude); c[2].enabled=false; assert(select(c,{true,true,true})==P::None); assert(select(c,{true,false,true},P::Claude)==P::None); assert(select({})==P::None); }
