#include "provider_selector.hpp"
#include <cassert>
using namespace mtb::ai;
int main(){
 using P=Provider;
 std::vector<Capability> c={
  {P::LocalNpu,true,true,true},
  {P::LocalGpu,true,true,true},
  {P::LocalCpu,true,true,true},
  {P::Claude,true,true,true}
 };
 assert(select(c)==P::LocalNpu);
 c[0].ready=false;
 assert(select(c)==P::LocalGpu);
 c[1].supports_task=false;
 assert(select(c)==P::LocalCpu);
 assert(select(c,{},P::Claude)==P::LocalCpu);
 assert(select(c,{true,true,true},P::Claude)==P::Claude);
 c[2].enabled=false;
 assert(select(c,{true,true,true})==P::None);
 assert(select(c,{true,false,true},P::Claude)==P::None);
 assert(select({})==P::None);

 // Resilient provider health tracking and local-first cooldown fallback.
 std::vector<Capability> healthy={
  {P::LocalNpu,true,true,true},
  {P::LocalGpu,true,true,true},
  {P::LocalCpu,true,true,true},
  {P::Claude,true,true,true}
 };
 ProviderHealthTracker tracker(2,10);
 assert(select_resilient(healthy,tracker,0)==P::LocalNpu);
 tracker.record_failure(P::LocalNpu,1);
 assert(select_resilient(healthy,tracker,2)==P::LocalNpu);
 tracker.record_failure(P::LocalNpu,3);
 assert(tracker.in_cooldown(P::LocalNpu,5));
 assert(select_resilient(healthy,tracker,5)==P::LocalGpu);
 assert(select_resilient(healthy,tracker,13)==P::LocalNpu);
 tracker.record_success(P::LocalNpu);
 assert(tracker.failures(P::LocalNpu)==0);
 tracker.record_failure(P::LocalNpu,20);
 tracker.record_failure(P::LocalNpu,21);
 tracker.record_failure(P::LocalGpu,21);
 tracker.record_failure(P::LocalGpu,22);
 assert(select_resilient(healthy,tracker,25)==P::LocalCpu);
 tracker.record_failure(P::LocalCpu,25);
 tracker.record_failure(P::LocalCpu,26);
 // Never silently escalate to Claude when local providers are degraded.
 assert(select_resilient(healthy,tracker,27,{true,true,true})==P::None);
 assert(select_resilient(healthy,tracker,27,{true,true,true},P::Claude)==P::Claude);
 return 0;
}
