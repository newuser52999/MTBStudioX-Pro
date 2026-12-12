#include "provider.hpp"
#include <cassert>
#include <limits>
using namespace mtb::video;
int main(){
 std::vector<Capability> caps={
  {Model::RealESRGAN,Operation::SpatialUpscale,true,true,true,false,false},
  {Model::SwinIR,Operation::SpatialUpscale,true,false,true,true,false},
  {Model::BasicVSRPP,Operation::TemporalUpscale,false,false,true,true,false},
  {Model::RIFE,Operation::Interpolate,true,true,true,false,false},
  {Model::Native,Operation::Reverse,true,true,true,true,false},
  {Model::Native,Operation::ExportFrames,true,true,true,true,false}
 };
 Request r{Operation::SpatialUpscale,Model::RealESRGAN,Device::CPU,4.,false};
 assert(select_provider(r,caps).status==Status::Disabled);
 r.enabled=true;
 assert(select_provider(r,caps).status==Status::Ready);
 r.device=Device::GPU;assert(select_provider(r,caps).status==Status::Unsupported);
 r.device=Device::NPU;assert(select_provider(r,caps).status==Status::Unsupported);
 r.device=Device::CPU;r.factor=3.;assert(select_provider(r,caps).status==Status::Unsupported);
 r.factor=std::numeric_limits<double>::quiet_NaN();assert(select_provider(r,caps).status==Status::Unsupported);
 r.factor=8.;assert(select_provider(r,caps).status==Status::Ready);
 r.model=Model::SwinIR;r.factor=4.;assert(select_provider(r,caps).status==Status::NotReady);
 r.model=Model::BasicVSRPP;r.operation=Operation::TemporalUpscale;assert(select_provider(r,caps).status==Status::NotInstalled);
 r.operation=Operation::Interpolate;r.model=Model::RIFE;r.factor=3.;assert(select_provider(r,caps).status==Status::Ready);
 r.operation=Operation::Reverse;r.model=Model::Native;r.factor=1.;assert(select_provider(r,caps).status==Status::Ready);
 r.operation=Operation::ExportFrames;assert(select_provider(r,caps).status==Status::Ready);
 r.model=Model::None;assert(select_provider(r,caps).status==Status::Unsupported);
}
