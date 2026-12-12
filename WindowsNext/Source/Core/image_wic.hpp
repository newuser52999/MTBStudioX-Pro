#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>
#include <utility>
#include <cstdint>
namespace mtb {
struct RgbaImage {unsigned width=0,height=0;std::vector<std::uint8_t> pixels;};
inline bool load_image(IWICImagingFactory* factory,const wchar_t* path,RgbaImage& result){
 if(!factory||!path||!*path)return false;
 try{
 Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
 Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
 Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
 if(FAILED(factory->CreateDecoderFromFilename(path,nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder))||
 FAILED(decoder->GetFrame(0,&frame))||FAILED(factory->CreateFormatConverter(&converter)))return false;
 UINT w=0,h=0;
 if(FAILED(frame->GetSize(&w,&h))||!w||!h||w>16384||h>16384)return false;
 if(FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
 RgbaImage temp;temp.width=w;temp.height=h;temp.pixels.resize(std::size_t(w)*h*4);
 if(FAILED(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(temp.pixels.size()),temp.pixels.data())))return false;
 result=std::move(temp);return true;
 }catch(...){return false;}
}
inline bool load_image_bounded(IWICImagingFactory* factory,const wchar_t* path,std::uint64_t available_bytes,std::uint64_t retained_bytes,RgbaImage& result){
 if(!factory||!path||!*path)return false;
 try{
 Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
 Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
 Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
 if(FAILED(factory->CreateDecoderFromFilename(path,nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder))||
    FAILED(decoder->GetFrame(0,&frame))||FAILED(factory->CreateFormatConverter(&converter)))return false;
 UINT w=0,h=0;
 if(FAILED(frame->GetSize(&w,&h))||!w||!h||w>16384||h>16384)return false;
 const std::uint64_t src=std::uint64_t(w)*h*4;
 constexpr std::uint64_t reserve=256ull*1024*1024;
 if(available_bytes<reserve)return false;
 auto remaining=available_bytes-reserve;
 if(retained_bytes>remaining)return false;
 remaining-=retained_bytes;
 if(remaining<7*src)return false;
 if(FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
 RgbaImage temp;temp.width=w;temp.height=h;temp.pixels.resize(static_cast<std::size_t>(src));
 if(FAILED(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(temp.pixels.size()),temp.pixels.data())))return false;
 result=std::move(temp);return true;
 }catch(...){return false;}
}
inline bool save_png(IWICImagingFactory* factory,const wchar_t* path,const RgbaImage& image){
 if(!factory||!path||!*path||!image.width||!image.height||image.width>16384||image.height>16384||image.pixels.size()!=std::size_t(image.width)*image.height*4)return false;
 Microsoft::WRL::ComPtr<IWICStream> stream;
 Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;
 Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
 if(FAILED(factory->CreateStream(&stream))||FAILED(stream->InitializeFromFilename(path,GENERIC_WRITE))||FAILED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder))||FAILED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache))||FAILED(encoder->CreateNewFrame(&frame,nullptr))||FAILED(frame->Initialize(nullptr))||FAILED(frame->SetSize(image.width,image.height)))return false;
 WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
 if(FAILED(frame->SetPixelFormat(&format))||!IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA))return false;
 try{
 std::vector<BYTE> row(std::size_t(image.width)*4);
 for(unsigned y=0;y<image.height;++y){
 const auto* src=image.pixels.data()+std::size_t(y)*image.width*4;
 for(unsigned x=0;x<image.width;++x){auto i=std::size_t(x)*4;row[i]=src[i+2];row[i+1]=src[i+1];row[i+2]=src[i];row[i+3]=src[i+3];}
 if(FAILED(frame->WritePixels(1,image.width*4,static_cast<UINT>(row.size()),row.data())))return false;
 }
 return SUCCEEDED(frame->Commit())&&SUCCEEDED(encoder->Commit());
 }catch(...){return false;}
}
}
