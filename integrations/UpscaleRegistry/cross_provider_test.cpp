#include "provider.hpp"
#include "../V2UP/provider/provider.hpp"
int main() {
 using namespace mtb::upscale;
 auto catalog=catalogue();
 Request r; r.id="limitless-purescale-2x";r.external_enabled=true;r.use=Use::Commercial;
 if (choose(catalog,r).status!=Status::LicenseDenied) return 2;
 r.id="v2up-realesrgan-x2";
 if (choose(catalog,r).status!=Status::NotInstalled) return 2;
 mtb::video::Request v{mtb::video::Operation::SpatialUpscale,mtb::video::Model::RealESRGAN,mtb::video::Device::CPU,2.,true};
 const std::vector<mtb::video::Capability> capabilities={{mtb::video::Model::RealESRGAN,mtb::video::Operation::SpatialUpscale,true,true,true,false,false}};
 if (mtb::video::select_provider(v,capabilities).status!=mtb::video::Status::Ready) return 2;
 // A ready V2UP worker cannot bypass unverified installation in the registry.
 if (choose(catalog,r).status!=Status::NotInstalled) return 2;
}
