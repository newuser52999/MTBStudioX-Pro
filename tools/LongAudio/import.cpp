#include "../../WindowsNext/Source/AppShell/long_wav_import.hpp"
#include <commdlg.h>
#include <iostream>

namespace fs=std::filesystem;
static fs::path choose(const wchar_t* title,const wchar_t* filter){
 std::vector<wchar_t> path(32768);
 OPENFILENAMEW dialog{};
 dialog.lStructSize=sizeof(dialog);
 dialog.lpstrFile=path.data();
 dialog.nMaxFile=static_cast<DWORD>(path.size());
 dialog.lpstrFilter=filter;
 dialog.lpstrTitle=title;
 dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 return GetOpenFileNameW(&dialog)?fs::path(path.data()):fs::path{};
}

int wmain(int argc,wchar_t** argv){
 const bool gui=argc==1;
 try{
  using mtb::app::AudioPlacement;
  auto mode=AudioPlacement::Append;
  if(!gui){
   if(argc==3&&std::wstring(argv[1])==L"--soundtrack")mode=AudioPlacement::ExtractLastVideo;
   else if(argc==4&&std::wstring(argv[1])==L"--align")mode=AudioPlacement::AlignLastVideo;
   else if(argc!=3){
    std::cerr<<"Usage: MTB-LongAudio.exe [--align] project.mtbx recording.wav\n"
               "       MTB-LongAudio.exe --soundtrack project.mtbx\n";
    return 2;
   }
  }
  const auto project=gui?choose(L"Select a saved MTBStudioX project",L"Project\0*.mtbx\0"):
                         fs::absolute(argv[mode==AudioPlacement::Append?1:2]);
  if(project.empty())return 0;
  if(gui){
   int action=MessageBoxW(nullptr,L"Use the last video on the timeline?\n\nYes  -  Add synchronized sound to that video\nNo  -  Append a WAV after all clips",
       L"MTBStudioX | Audio placement",MB_YESNOCANCEL|MB_ICONQUESTION);
   if(action==IDCANCEL||!action)return 0;
   if(action==IDYES){
    action=MessageBoxW(nullptr,L"Use the MP4's own audio track?\n\nYes  -  Extract the first embedded audio track\nNo  -  Choose a matching full-length WAV",
       L"MTBStudioX | Video sound",MB_YESNOCANCEL|MB_ICONQUESTION);
    if(action==IDCANCEL||!action)return 0;
    mode=action==IDYES?AudioPlacement::ExtractLastVideo:AudioPlacement::AlignLastVideo;
   }
  }
  fs::path input;
  if(mode!=AudioPlacement::ExtractLastVideo){
   input=gui?choose(L"Select a mono or stereo WAV",L"Recording\0*.wav\0"):fs::absolute(argv[argc-1]);
   if(input.empty())return 0;
  }
  if(gui&&MessageBoxW(nullptr,L"Create a new project copy and WAV beside the original? Existing audio stays in the mix.",
       L"MTBStudioX | Long audio",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return 0;
  const auto initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  struct Cleanup {HRESULT hr;~Cleanup(){if(SUCCEEDED(hr))CoUninitialize();}} cleanup{initialized};
  std::cout<<"Preparing audio and validating the recording. Large files take time.\n"<<std::flush;
  const auto result=mtb::app::import_long_wav(project,input,mode);
  if(!result.project.empty()){
   const auto message=L"Open this new copy in MTBStudioX Pro:\n"+result.project.wstring()+
    L"\n\nRecording starts at "+std::to_wstring(result.start_ms)+L" ms. Keep the new WAV beside the project.";
   if(gui)MessageBoxW(nullptr,message.c_str(),L"Recording added",MB_OK|MB_ICONINFORMATION);
   else std::cout<<result.project.u8string()<<"\n";
   return 0;
  }
 }catch(const mtb::app::RecordingSpaceError& error){
  if(gui)MessageBoxW(nullptr,error.message.c_str(),L"Recording import stopped",MB_OK|MB_ICONWARNING);
  else std::wcerr<<error.message<<L"\n";
  return 1;
 }catch(const std::exception& error){std::cerr<<error.what()<<"\n";}
 if(gui)MessageBoxW(nullptr,L"Could not create the project copy. Check free space and file formats. Video sync needs a saved video clip. For extraction the original imported MP4 must have supported mono or stereo audio. Use mono or stereo PCM or float WAV and keep the timeline under 24 hours.",
                     L"Recording import failed",MB_OK|MB_ICONERROR);
 std::cerr<<"Recording import failed.\n";
 return 1;
}
