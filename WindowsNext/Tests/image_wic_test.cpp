#include "../Source/Core/image_wic.hpp"
#include <iostream>
int main(){
 if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
 int result=0;
 {
 Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
 wchar_t dir[MAX_PATH]{},path[MAX_PATH]{};
 if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))result=2;
 else if(!GetTempPathW(MAX_PATH,dir)||!GetTempFileNameW(dir,L"MTB",0,path))result=3;
 else{
 mtb::RgbaImage src{2,2,{0,10,20,255,200,100,50,255,40,60,80,128,255,0,100,0}},dst;
 if(!mtb::save_png(factory.Get(),path,src))result=4;
 else if(!mtb::load_image(factory.Get(),path,dst))result=5;
 else if(dst.width!=src.width||dst.height!=src.height||dst.pixels!=src.pixels)result=6;
 DeleteFileW(path);
 if(!result&&(mtb::load_image(factory.Get(),path,dst)||dst.pixels!=src.pixels))result=7;
 }
 }
 if(result)std::cerr<<"WIC roundtrip failure stage: "<<result<<"\n";
 CoUninitialize();return result;
}
