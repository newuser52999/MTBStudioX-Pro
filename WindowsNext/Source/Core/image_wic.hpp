#pragma once
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>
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
}
