#include "provider.hpp"
#include <cassert>
using namespace mtb::upscale;
int main(){
 auto models=catalogue();
 Request r; r.id="limitless-purescale-2x";r.scale=2;
 assert(choose(models,r).status==Status::Disabled);
 r.external_enabled=true;
 assert(choose(models,r).status==Status::LicenseDenied);
 r.use=Use::Personal;
 assert(choose(models,r).status==Status::Incompatible); // no device inference from model name
 models[2].cpu=true;
 assert(choose(models,r).status==Status::NotInstalled);
 models[2].installed=true;models[2].ready=true;
 assert(choose(models,r).status==Status::Ready);
 r.use=Use::Commercial;r.commercial_license_evidence=true;
 assert(choose(models,r).status==Status::LicenseDenied); // metadata must be changed after license review
 models[2].license=License::CommercialApproved;
 assert(choose(models,r).status==Status::Ready);
 r.commercial_license_evidence=false;
 assert(choose(models,r).status==Status::LicenseDenied);
 r.id="missing";assert(choose(models,r).status==Status::NoMatch);
 r.id="mtb-lsr-native";r.scale=2;r.external_enabled=false;
 models[0].installed=true;models[0].ready=true;
 assert(choose(models,r).status==Status::Ready);
 r.device=Device::NPU;assert(choose(models,r).status==Status::Incompatible);
 r.id="v2up-realesrgan-x2";r.device=Device::CPU;r.scale=3;r.external_enabled=true;
 assert(choose(models,r).status==Status::Incompatible);
}
