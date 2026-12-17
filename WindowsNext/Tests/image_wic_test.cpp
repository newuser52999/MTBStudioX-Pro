#include "../Source/Core/image_wic.hpp"
#include "../Source/Core/windows_video_scene_thumbnail_store.hpp"

#include <iostream>
#include <filesystem>\n#include <fstream>

int main()
{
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

  std::filesystem::path project=std::filesystem::path(dir)/
      (L"MTBVideoThumb_" + std::to_wstring(GetCurrentProcessId()));
  std::error_code ec;
  std::filesystem::remove_all(project,ec);
  std::filesystem::create_directories(project,ec);
  if(!result&&ec)result=8;
  if(!result){
   mtb::media::VideoSceneList scenes;
   mtb::media::EditableVideoScene scene;
   scene.id=77;scene.source_video_asset_id=12;
   scene.source_start_ms=0;scene.source_end_ms=1000;
   scene.timeline_start_ms=0;scene.name="Opening";
   if(!scenes.add(scene))result=9;
   mtb::media::WindowsVideoSceneThumbnailStore store(project,factory.Get(),64);
   if(!result&&!store.ready())result=10;
   mtb::RgbaImage large{128,64,{}};
   large.pixels.resize(128U*64U*4U,127U);
   if(!result&&!store.save(scene,large,scenes))result=11;
   const auto* saved=scenes.find(77);
   if(!result&&(!saved||saved->thumbnail_relative_path!="Thumbnails/VideoScenes/scene_77.png"))result=12;
   const auto thumbnail=project/L"Thumbnails"/L"VideoScenes"/L"scene_77.png";
   mtb::RgbaImage decoded;
   if(!result&&(!mtb::load_image(factory.Get(),thumbnail.wstring().c_str(),decoded)||
       decoded.width!=64||decoded.height!=32))result=13;
   if(!result&&store.save(scene,large,scenes))result=14;
   // Project reopen validation keeps a valid PNG and clears missing/corrupt refs.
   mtb::media::EditableVideoScene missing=scene;
   missing.id=78;missing.name="Missing thumbnail";
   if(!result&&(!scenes.add(missing)||
       !scenes.set_thumbnail(78,"Thumbnails/VideoScenes/missing.png")))result=17;
   mtb::media::EditableVideoScene corrupt=scene;
   corrupt.id=79;corrupt.name="Corrupt thumbnail";
   if(!result&&(!scenes.add(corrupt)||
       !scenes.set_thumbnail(79,"Thumbnails/VideoScenes/corrupt.png")))result=18;
   const auto corrupt_path=project/L"Thumbnails"/L"VideoScenes"/L"corrupt.png";
   if(!result){std::ofstream broken(corrupt_path,std::ios::binary);
       broken<<"not a PNG";if(!broken)result=19;}
   if(!result){
       const auto report=store.validate_thumbnails(scenes);
       if(report.valid!=1||report.missing!=1||report.invalid!=1||
          report.cleared_references!=2||
          !scenes.find(77)||scenes.find(77)->thumbnail_relative_path.empty()||
          !scenes.find(78)->thumbnail_relative_path.empty()||
          !scenes.find(79)->thumbnail_relative_path.empty())result=20;
   }
   if(!result&&!store.remove(scene,scenes))result=15;
   if(!result&&(!scenes.find(77)->thumbnail_relative_path.empty()||
       std::filesystem::exists(thumbnail)))result=16;
  }
  std::filesystem::remove_all(project,ec);
 }
 }
 if(result)std::cerr<<"WIC/thumbnail roundtrip failure stage: "<<result<<"\n";
 CoUninitialize();return result;
}
