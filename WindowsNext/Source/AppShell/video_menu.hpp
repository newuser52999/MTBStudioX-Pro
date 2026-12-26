#pragma once
#include "video_session.hpp"
#include <commdlg.h>
namespace mtb::video {
class Menu {
 Session job;
 Settings options;
 HMENU video=nullptr;
 static void info(HWND w,const std::wstring& text){
  MessageBoxW(w,text.c_str(),L"MTBStudioX Video",MB_OK|MB_ICONINFORMATION);
 }
 static std::wstring choose(HWND w,const wchar_t* title,const wchar_t* types,bool save=false){
  std::vector<wchar_t> path(32768);
  OPENFILENAMEW d{};d.lStructSize=sizeof(d);d.hwndOwner=w;d.lpstrTitle=title;
  d.lpstrFile=path.data();d.nMaxFile=DWORD(path.size());d.lpstrFilter=types;
  d.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?0:OFN_FILEMUSTEXIST);
  if(save)d.lpstrDefExt=L"mp4";
  if(!(save?GetSaveFileNameW(&d):GetOpenFileNameW(&d)))return {};
  return path.data();
 }
 static void rates(HMENU menu,UINT base){
  AppendMenuW(menu,MF_STRING,base,L"60 FPS");
  AppendMenuW(menu,MF_STRING,base+1,L"120 FPS");
  AppendMenuW(menu,MF_STRING,base+2,L"240 FPS (experimental)");
 }
 void label(HWND w,const std::wstring& text){
  ModifyMenuW(GetMenu(w),1,MF_BYPOSITION|MF_POPUP,reinterpret_cast<UINT_PTR>(video),text.c_str());
  DrawMenuBar(w);
 }
 void launch(HWND w,UINT command,Dx12Viewport& view,Dx12Device& device,bool ready){
  std::error_code ec;
  if(!std::filesystem::is_regular_file(ffmpeg(),ec)){
   info(w,L"Missing media/ffmpeg.exe. Repair the installation or extract the complete portable ZIP.");return;
  }
  auto s=options;
  const bool live=command<41010;
  s.youtube=command==41013;
  s.fps=command%10<3?60u<<(command%10):60u;
  s.slow=command==41014?2:command==41015?4:1;
  if(live){
   if(!ready||!view.frame_ready()){info(w,L"Start the DirectX 12 preview first.");return;}
   s.source=Source::Preview;
   if(s.hdr){info(w,L"The preview is SDR. Turn off HDR to record.");return;}
  }else if(command>=41020){
   auto image=choose(w,L"First numbered frame",L"Images\0*.png;*.jpg;*.tif;*.tiff;*.exr\0\0");
   if(image.empty())return;
   if(!sequence(s,image)){info(w,L"Use numbered frames such as scene0001.png.");return;}
   int add=MessageBoxW(w,L"Add a soundtrack from a file?",L"Offline render",MB_YESNOCANCEL);
   if(add==IDCANCEL)return;
   if(add==IDYES){
    s.audio=choose(w,L"Soundtrack",L"Audio\0*.wav;*.flac;*.aac;*.m4a;*.mp3;*.ogg\0\0");
    if(s.audio.empty())return;
   }
  }else{
   s.input=choose(w,L"Source video",L"Video\0*.mp4;*.mov;*.mkv;*.avi;*.webm;*.m4v\0\0");
   if(s.input.empty())return;
  }
  if(s.hdr&&(s.youtube||s.codec==Codec::H264)){
   info(w,L"Use HEVC or AV1 for HDR. The YouTube preset requires SDR input.");return;
  }
  if(s.hdr&&MessageBoxW(w,L"Confirm that your source is already BT.2020 PQ HDR. This does not convert SDR to HDR.",L"10-bit export",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
  Path output=choose(w,L"Save as a new MP4",L"MP4 video\0*.mp4\0\0",true);
  if(output.empty())return;
  if(_wcsicmp(output.extension().c_str(),L".mp4")||std::filesystem::exists(output,ec)||ec){
   info(w,L"Choose an unused .mp4 file name.");return;
  }
  try{
   if(live){
    if(!view.begin_capture(device,s.width,s.height))throw std::runtime_error("capture");
    SendMessageW(w,WM_TIMER,1,1);
    if(!view.frame_ready()||!job.frame(view))throw std::runtime_error("frame");
   }
   job.start(w,s,output);
  }catch(...){
   if(live)view.end_capture();
   job.collect();info(w,L"Could not start video output. Check the preview and output directory.");return;
  }
  label(w,(live?L"Video  [REC ":L"Video  [Export ")+std::to_wstring(s.fps)+L" FPS]");
 }
public:
 void install(HWND w,audio::WindowsWasapiBackend& sound){
  HMENU bar=GetMenu(w);if(!bar)return;video=CreatePopupMenu();
  auto submenu=[&](const wchar_t* title){
   HMENU part=CreatePopupMenu();AppendMenuW(video,MF_POPUP,reinterpret_cast<UINT_PTR>(part),title);return part;
  };
  rates(submenu(L"Record preview and app audio"),41000);
  AppendMenuW(video,MF_STRING,41030,L"Stop recording and save");
  AppendMenuW(video,MF_SEPARATOR,0,nullptr);
  auto files=submenu(L"Export video file");rates(files,41010);
  AppendMenuW(files,MF_STRING,41014,L"120 to 60 FPS (half speed)");
  AppendMenuW(files,MF_STRING,41015,L"240 to 60 FPS (quarter speed)");
  AppendMenuW(video,MF_STRING,41013,L"YouTube 60 FPS (SDR, H.264)");
  rates(submenu(L"Render numbered images offline"),41020);
  AppendMenuW(video,MF_STRING,41031,L"Cancel and discard output");
  AppendMenuW(video,MF_SEPARATOR,0,nullptr);
  HMENU codecs=submenu(L"Codec"),encoders=submenu(L"Encoder");
  UINT id=41040;
  for(auto name:{L"H.264",L"HEVC",L"AV1"})AppendMenuW(codecs,MF_STRING,id++,name);
  AppendMenuW(encoders,MF_STRING,41050,L"Software");
  AppendMenuW(encoders,MF_STRING,41051,L"AMD AMF");
  AppendMenuW(encoders,MF_STRING,41053,L"Intel Quick Sync");
  AppendMenuW(video,MF_STRING,41060,L"10-bit HDR export (PQ sources only)");
  CheckMenuRadioItem(codecs,41040,41042,41040,MF_BYCOMMAND);
  CheckMenuRadioItem(encoders,41050,41053,41050,MF_BYCOMMAND);
  AppendMenuW(bar,MF_POPUP,reinterpret_cast<UINT_PTR>(video),L"&Video");
  DrawMenuBar(w);
  sound.on_rendered=[this,&sound](const float* p,size_t n,const audio::AudioFormat& f){job.audio(p,n,f,sound.stream_generation());};
 }
 bool recording()const{return job.recording();}
 bool handle(HWND w,UINT m,WPARAM a,LPARAM b,Dx12Viewport& view,Dx12Device& device,bool ready){
  if(m==tick){
   if(job.recording()){
    if(ready&&!IsIconic(w))SendMessageW(w,WM_TIMER,1,1);
    if(!ready||IsIconic(w)||!view.frame_ready()||!job.frame(view)){
     job.end();view.end_capture();label(w,L"Video  [Finalizing]");
    }
   }
   return true;
  }
  if(m==finished){
   if(!job.active())return true;
   if(job.live)view.end_capture();
   job.collect();label(w,L"&Video");
   if(job.success){
    auto message=L"Saved "+job.destination.wstring();
    if(job.live)message+=L"\nRepeated frames: "+std::to_wstring(job.repeated)+L" / "+std::to_wstring(job.total);
    info(w,message);
   }else if(!job.cancelled())info(w,L"Encoding failed. Check disk space and encoder support or try software H.264. FFmpeg log if available:\n"+job.log.wstring());
   return true;
  }
  if(m==WM_CLOSE&&job.active()){
   if(job.recording()){job.end();view.end_capture();label(w,L"Video  [Finalizing]");}
   info(w,L"Video output is active. Wait for completion or cancel it in Video before closing.");return true;
  }
  if(m!=WM_COMMAND||b||LOWORD(a)<41000||LOWORD(a)>41060)return false;
  UINT id=LOWORD(a);
  if(job.active()){
   if(id==41031|| (id==41030&&job.recording())){
    job.end(id==41031);
    if(job.live)view.end_capture();
    label(w,L"Video  [Finalizing]");
   }else info(w,L"Finish the active video job first.");
  }else if(id>=41040&&id<=41042){
   options.codec=Codec(id-41040);CheckMenuRadioItem(video,41040,41042,id,MF_BYCOMMAND);
  }else if(id==41050||id==41051||id==41053){
   options.encoder=id==41053?Encoder::Intel:Encoder(id-41050);
   CheckMenuRadioItem(video,41050,41053,id,MF_BYCOMMAND);
  }else if(id==41060){
   options.hdr=!options.hdr;CheckMenuItem(video,id,options.hdr?MF_CHECKED:MF_UNCHECKED);
  }else if(id<41030)launch(w,id,view,device,ready);
  return true;
 }
};
}
