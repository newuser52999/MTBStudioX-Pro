#include "provider.hpp"
#include <cstdint>
#include <limits>
#include "temporal_window.hpp"
using namespace mtb::upscale;
// These checks remain active even for NDEBUG builds.
static bool relay_window_checks() {
 for (unsigned size=2; size<=TemporalWindowCursor::max_window; ++size) {
  for (std::uint64_t frames=1; frames<=1000; ++frames) {
   TemporalWindowCursor cursor(frames,size);
   std::uint64_t emitted=0, previous_end=0;
   unsigned windows=0;
   while (auto w=cursor.next()) {
    if (++windows>frames || w->count==0 || w->count>size ||
        w->skip_output!=(windows==1?0u:1u) ||
        w->first!=(windows==1?0:previous_end) ||
        w->first+w->count>frames || (windows>1 && w->count<2)) return false;
    for (unsigned i=w->skip_output;i<w->count;++i)
     if (w->first+i!=emitted++) return false;
    previous_end=w->first+w->count-1u;
   }
   if (!cursor.valid() || emitted!=frames || cursor.next()) return false;
  }
 }
 for (unsigned bad : {0u,1u,17u,std::numeric_limits<unsigned>::max()}) {
  TemporalWindowCursor cursor(16,bad);
  if (cursor.valid() || cursor.next()) return false;
 }
 TemporalWindowCursor empty(0);
 if (empty.valid() || empty.next()) return false;
 TemporalWindowCursor huge(std::numeric_limits<std::uint64_t>::max());
 auto first=huge.next(), second=huge.next();
 if (!first || !second || first->first!=0 || second->first!=15) return false;
 auto models=catalogue();
 for (int scale : {2,4}) {
  Request r;
  r.id=scale==2?"relayvsr-x2":"relayvsr-x4";
  r.scale=scale;
  if (choose(models,r).status!=Status::Disabled) return false;
  r.external_enabled=true;
  for (Device device : {Device::CPU,Device::GPU,Device::NPU}) {
   r.device=device;
   if (choose(models,r).status!=Status::LicenseDenied) return false;
   r.commercial_license_evidence=true;
   if (choose(models,r).status!=Status::LicenseDenied) return false;
  }
  auto candidate=models;
  bool found=false;
  for (auto& model : candidate) {
   if (model.id!=r.id) continue;
   found=true;
   if (model.installed || model.ready || model.cpu || model.gpu || model.npu ||
       model.scales.size()!=1 || model.scales[0]!=scale) return false;
   // Mock only: verified metadata still cannot activate an absent worker.
   model.license=License::CommercialApproved;
   model.cpu=true;
  }
  if (!found) return false;
  r.device=Device::CPU;
  if (choose(candidate,r).status!=Status::NotInstalled) return false;
  r.scale=scale==2?4:2;
  if (choose(candidate,r).status!=Status::Incompatible) return false;
 }
 return true;
}
int main(){
 if (!relay_window_checks()) return 1;
 auto models=catalogue();
 Request r; r.id="limitless-purescale-2x";r.scale=2;
 if (choose(models,r).status!=Status::Disabled) return 2;
 r.external_enabled=true;
 if (choose(models,r).status!=Status::LicenseDenied) return 2;
 r.use=Use::Personal;
 if (choose(models,r).status!=Status::Incompatible) return 2; // no device inference from model name
 models[2].cpu=true;
 if (choose(models,r).status!=Status::NotInstalled) return 2;
 models[2].installed=true;models[2].ready=true;
 if (choose(models,r).status!=Status::Ready) return 2;
 r.use=Use::Commercial;r.commercial_license_evidence=true;
 if (choose(models,r).status!=Status::LicenseDenied) return 2; // metadata must be changed after license review
 models[2].license=License::CommercialApproved;
 if (choose(models,r).status!=Status::Ready) return 2;
 r.commercial_license_evidence=false;
 if (choose(models,r).status!=Status::LicenseDenied) return 2;
 r.id="missing";if (choose(models,r).status!=Status::NoMatch) return 2;
 r.id="mtb-lsr-native";r.scale=2;r.external_enabled=false;
 models[0].installed=true;models[0].ready=true;
 if (choose(models,r).status!=Status::Ready) return 2;
 r.device=Device::NPU;if (choose(models,r).status!=Status::Incompatible) return 2;
 r.id="v2up-realesrgan-x2";r.device=Device::CPU;r.scale=3;r.external_enabled=true;
 if (choose(models,r).status!=Status::Incompatible) return 2;
}
