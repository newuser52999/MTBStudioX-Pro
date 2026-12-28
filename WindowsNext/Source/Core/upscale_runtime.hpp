#pragma once
#include "cpu_upscale.hpp"
#include "unified_resolution.hpp"
#include <functional>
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
using ResizeAdapter=std::function<bool(const std::vector<std::uint8_t>&,unsigned,unsigned,unsigned,unsigned,std::vector<std::uint8_t>&)>;
inline bool execute(const settings::UpscaleSelection& selection,const ResizeAdapter& gpu,const ResizeAdapter& npu,const std::vector<std::uint8_t>& src,unsigned w,unsigned h,unsigned dw,unsigned dh,std::vector<std::uint8_t>& dst){
 if(selection.result.status!=Status::Ready||selection.result.backend!=Backend::NativeLSR)return false;
 if(selection.device==settings::Compute::CPU)return execute_native(selection,src,w,h,dw,dh,dst);
 if(!w||!h||!dw||!dh||w>16384||h>16384||dw>16384||dh>16384||src.size()!=std::size_t(w)*h*4)return false;
 const auto* adapter=selection.device==settings::Compute::GPU?&gpu:selection.device==settings::Compute::NPU?&npu:nullptr;
 if(!adapter||!*adapter)return false;
 try{std::vector<std::uint8_t> out;if(!(*adapter)(src,w,h,dw,dh,out)||out.size()!=std::size_t(dw)*dh*4)return false;dst.swap(out);return true;}catch(...){return false;}
}
}
