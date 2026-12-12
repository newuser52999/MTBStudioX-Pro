#include "../Source/Core/lsr_render_features.hpp"
int main(){
 using namespace mtb::lsr;
 auto cpu=cpu_reference_features();
 if(!cpu.available||cpu.vendor_specific||cpu.hdr_denoise)return 1;
 auto optix=unavailable_provider(Provider::OptixOptional);
 if(can_render(optix,Integrator::PathTracing)||!optix.vendor_specific)return 2;
 RenderSettings settings;
 if(!settings.valid(cpu))return 3;
 settings.denoise=true;if(settings.valid(cpu))return 4;
 settings.denoise=false;settings.samples_per_pixel=0;if(settings.valid(cpu))return 5;
 settings.samples_per_pixel=16;settings.sampling=Sampling::CorrelatedMultiJittered;
 if(settings.valid(cpu))return 6;
 RenderFeatures dx=unavailable_provider(Provider::DirectX12);
 dx.available=true;dx.ray_acceleration=true;dx.multiple_importance_sampling=true;dx.hdr_denoise=true;
 settings.denoise=true;if(!settings.valid(dx))return 7;
 dx.ray_acceleration=false;if(settings.valid(dx))return 8;
 return 0;
}
