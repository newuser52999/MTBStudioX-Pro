#pragma once
#include "cpu_upscale.hpp"
#include "upscale_selection.hpp"
namespace mtb::upscale {
inline std::vector<Model> runtime_catalogue(){
 auto models=catalogue();
 for(auto& m:models)if(m.id=="mtb-lsr-native"){m.installed=true;m.ready=true;}
 return models;
}
inline bool execute_native(const settings::UpscaleSelection& selection,const std::vector<std::uint8_t>& src,unsigned w,unsigned h,unsigned dw,unsigned dh,std::vector<std::uint8_t>& dst){
 if(selection.result.status!=Status::Ready||selection.result.backend!=Backend::NativeLSR||selection.device!=settings::Compute::CPU)return false;
 return resize_rgba(src,w,h,dw,dh,dst);
}
}
