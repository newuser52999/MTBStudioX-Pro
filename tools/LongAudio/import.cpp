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
  if(!gui&&argc!=3){
   std::cerr<<"Usage: MTB-LongAudio.exe project.mtbx recording.wav\n";
   return 2;
  }
  const auto project=gui?choose(L"Select a saved MTBStudioX project",L"Project\0*.mtbx\0"):fs::absolute(argv[1]);
  if(project.empty())return 0;
  const auto input=gui?choose(L"Select a mono or stereo WAV",L"Recording\0*.wav\0"):fs::absolute(argv[2]);
  if(input.empty())return 0;
  if(gui&&MessageBoxW(nullptr,L"Append the recording to a NEW project copy beside the original? This makes a separate WAV copy and requires free disk space.",
       L"MTBStudioX | Long audio",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return 0;
  std::cout<<"Copying and validating the recording. Large files take time.\n"<<std::flush;
  const auto result=mtb::app::import_long_wav(project,input);
  if(!result.project.empty()){
   const auto message=L"Open this new copy in MTBStudioX Pro:\n"+result.project.wstring()+
    L"\n\nRecording starts at "+std::to_wstring(result.start_ms)+L" ms. Keep the new WAV beside the project.";
   if(gui)MessageBoxW(nullptr,message.c_str(),L"Recording added",MB_OK|MB_ICONINFORMATION);
   else std::cout<<result.project.u8string()<<"\n";
   return 0;
  }
 }catch(const std::exception& error){std::cerr<<error.what()<<"\n";}
 if(gui)MessageBoxW(nullptr,L"Could not create the project copy. Check disk space, the project and recording format. Use mono or stereo PCM or float WAV and keep the timeline under 24 hours.",
                     L"Recording import failed",MB_OK|MB_ICONERROR);
 std::cerr<<"Recording import failed.\n";
 return 1;
}
