#pragma once
#include "image_wic.hpp"
#include "dx12_sprite_upload.hpp"
namespace mtb::sprites {
inline bool upload_image(ID3D12Device* device,ID3D12GraphicsCommandList* list,const RgbaImage& image,TextureUpload& output,ai::v2::gpu::Fault* fault=nullptr){
 return record_texture_upload(device,list,image.width,image.height,image.pixels.data(),image.pixels.size(),output,fault);
}
inline bool upload_image_file_bounded(IWICImagingFactory* factory,const wchar_t* path,ID3D12Device* device,ID3D12GraphicsCommandList* list,std::uint64_t available_bytes,std::uint64_t retained_bytes,TextureUpload& output){
 if(!device||!list||output.texture||output.staging)return false;
 RgbaImage image;
 return load_image_bounded(factory,path,available_bytes,retained_bytes,image)&&upload_image(device,list,image,output);
}
inline bool upload_image_file(IWICImagingFactory* factory,const wchar_t* path,ID3D12Device* device,ID3D12GraphicsCommandList* list,TextureUpload& output){
 if(!device||!list||output.texture||output.staging)return false;
 RgbaImage image;
 return load_image(factory,path,image)&&upload_image(device,list,image,output);
}
}
