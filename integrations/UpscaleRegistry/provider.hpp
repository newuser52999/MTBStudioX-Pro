#pragma once
// Original MTBStudioX Pro neutral upscaling selector. Metadata only; never executes model weights.
#include <cmath>
#include <string>
#include <vector>
namespace mtb::upscale {
enum class Backend { NativeLSR, V2UP, ExternalModel };
enum class Device { CPU, GPU, NPU };
enum class Use { Personal, Commercial };
enum class License { Native, Apache2, NonCommercial, Unknown, CommercialApproved };
enum class Status { Disabled, NoMatch, LicenseDenied, Incompatible, NotInstalled, Ready };
struct Model {
 std::string id;
 Backend backend=Backend::NativeLSR;
 License license=License::Unknown;
 bool installed=false, ready=false, cpu=false, gpu=false, npu=false;
 std::vector<int> scales;
};
struct Request {
 std::string id;
 Device device=Device::CPU;
 Use use=Use::Commercial;
 int scale=2;
 bool external_enabled=false;
 bool commercial_license_evidence=false;
};
struct Result {Status status=Status::NoMatch;Backend backend=Backend::NativeLSR;};
inline bool supports_scale(const Model& model,int scale) noexcept {
 for(int s:model.scales)if(s==scale)return true;
 return false;
}
inline Result choose(const std::vector<Model>& models,const Request& r) noexcept {
 if(r.id.empty()||r.scale<=0||r.scale>16)return {};
 for(const auto& model:models) {
  if(model.id!=r.id)continue;
  if(model.backend!=Backend::NativeLSR&&!r.external_enabled) return {Status::Disabled,model.backend};
  if(model.license==License::Unknown) return {Status::LicenseDenied,model.backend};
  if(model.license==License::NonCommercial) {
   // NonCommercial models are not released for commercial use on metadata assertion alone.
   if(r.use==Use::Commercial) return {Status::LicenseDenied,model.backend};
  }
  if(model.license==License::CommercialApproved && !r.commercial_license_evidence)
   return {Status::LicenseDenied,model.backend};
  if(!supports_scale(model,r.scale))return {Status::Incompatible,model.backend};
  bool device_ok=(r.device==Device::CPU&&model.cpu)||(r.device==Device::GPU&&model.gpu)||(r.device==Device::NPU&&model.npu);
  if(!device_ok)return {Status::Incompatible,model.backend};
  if(!model.installed)return {Status::NotInstalled,model.backend};
  return {model.ready?Status::Ready:Status::NotInstalled,model.backend};
 }
 return {};
}
// Catalogue entries are *not installed* or executable; model files and device support require
// independent verification before a producer marks a capability ready.
inline std::vector<Model> catalogue() {
 return {
  {"mtb-lsr-native",Backend::NativeLSR,License::Native,false,false,true,false,false,{1,2,4}},
  {"v2up-realesrgan-x2",Backend::V2UP,License::Apache2,false,false,true,false,false,{2}},
  {"limitless-purescale-2x",Backend::ExternalModel,License::NonCommercial,false,false,false,false,false,{2}},
  {"limitless-purescale-4x",Backend::ExternalModel,License::NonCommercial,false,false,false,false,false,{4}},
  {"limitless-purevision-1x",Backend::ExternalModel,License::NonCommercial,false,false,false,false,false,{1}},
  {"limitless-purevision-2x",Backend::ExternalModel,License::NonCommercial,false,false,false,false,false,{2}},
  // RelayVSR model pairs require individual licence and local runtime verification.
  {"relayvsr-x2",Backend::ExternalModel,License::Unknown,false,false,false,false,false,{2}},
  {"relayvsr-x4",Backend::ExternalModel,License::Unknown,false,false,false,false,false,{4}}
 };
}
}
