#pragma once
#include "settings.hpp"
#include "../../../integrations/UpscaleRegistry/provider.hpp"
namespace mtb::settings {
struct UpscaleSelection {upscale::Result result; Compute device=Compute::Automatic;};
inline UpscaleSelection select_upscaler(const std::vector<upscale::Model>& models,upscale::Request request,Compute preferred,bool fallback){
 using namespace upscale;
 const Compute order[]={Compute::NPU,Compute::GPU,Compute::CPU};
 auto attempt=[&](Compute c){request.device=c==Compute::NPU?Device::NPU:c==Compute::GPU?Device::GPU:Device::CPU;return UpscaleSelection{choose(models,request),c};};
 if(preferred!=Compute::Automatic){
 auto r=attempt(preferred);if(r.result.status!=Status::Incompatible||!fallback)return r;
 }
 UpscaleSelection last{};
 for(auto c:order){if(c==preferred)continue;last=attempt(c);if(last.result.status!=Status::Incompatible)return last;}
 return last;
}
}
