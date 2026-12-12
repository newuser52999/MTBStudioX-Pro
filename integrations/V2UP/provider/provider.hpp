#pragma once
// Independent MTBStudioX Pro capability/operation policy; no V2UP source copied.
#include <cmath>
#include <string>
#include <vector>
namespace mtb::video {
enum class Operation { SpatialUpscale, TemporalUpscale, Interpolate, Reverse, ExportFrames };
enum class Model { None, RealESRGAN, SwinIR, BasicVSRPP, RIFE, Native };
enum class Device { CPU, GPU, NPU };
enum class Status { Disabled, Unsupported, NotInstalled, NotReady, Ready };
struct Capability { Model model; Operation operation; bool installed=false; bool ready=false; bool cpu=true; bool gpu=false; bool npu=false; };
struct Request { Operation operation=Operation::SpatialUpscale; Model model=Model::None; Device device=Device::CPU; double factor=2.; bool enabled=false; };
struct Decision { Status status=Status::Disabled; Model selected=Model::None; bool ready=false; };
inline bool valid_factor(Operation op, Model model, double factor) noexcept {
 if(!std::isfinite(factor) || factor<=0.)return false;
 switch(op){
  case Operation::SpatialUpscale:
   if(model==Model::RealESRGAN)return factor==2. || factor==4. || factor==8.;
   if(model==Model::SwinIR)return factor==2. || factor==4.;
   return false;
  case Operation::TemporalUpscale: return model==Model::BasicVSRPP && factor==4.;
  case Operation::Interpolate: return model==Model::RIFE && (factor==2. || factor==3. || factor==4.);
  case Operation::Reverse: return model==Model::Native && factor==1.;
  case Operation::ExportFrames: return model==Model::Native && factor==1.;
 } return false;
}
inline Decision select_provider(const Request& r,const std::vector<Capability>& caps) noexcept {
 if(!r.enabled)return {};
 if(!valid_factor(r.operation,r.model,r.factor))return {Status::Unsupported,Model::None,false};
 for(const auto& cap:caps){
  if(cap.model!=r.model||cap.operation!=r.operation)continue;
  if(!cap.installed)return {Status::NotInstalled,cap.model,false};
  bool device=(r.device==Device::CPU&&cap.cpu)||(r.device==Device::GPU&&cap.gpu)||(r.device==Device::NPU&&cap.npu);
  if(!device)return {Status::Unsupported,cap.model,false};
  return cap.ready?Decision{Status::Ready,cap.model,true}:Decision{Status::NotReady,cap.model,false};
 }return {Status::NotInstalled,Model::None,false};
}
}
