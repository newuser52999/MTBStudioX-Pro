#pragma once
#include "../Core/video_output.hpp"
#include <windows.h>
#include <filesystem>
#include <atomic>
#include <thread>

namespace mtb::video {
using Path=std::filesystem::path;
struct Handle {
 HANDLE h=nullptr;
 Handle()=default;
 Handle(const Handle&)=delete;
 Handle& operator=(const Handle&)=delete;
 void close(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);h=nullptr;}
 ~Handle(){close();}
};
inline Path ffmpeg(){
 wchar_t path[32768]{};
 auto n=GetModuleFileNameW(nullptr,path,32768);
 if(!n||n>=32768)return {};
 const auto folder=Path(path).parent_path();
 const auto bundled=folder/L"media"/L"ffmpeg.exe";
 std::error_code ec;
 // Older portable releases used an app-local executable at the root.
 return std::filesystem::is_regular_file(bundled,ec)?bundled:folder/L"ffmpeg.exe";
}
class Process {
 Handle process,pipe;
public:
 bool start(const Args& args,const Path& log){
  const Path exe=ffmpeg();
  if(exe.empty())return false;
  // Arguments are switches or complete file names. Never invoke a command shell.
  std::wstring cmd=L"\""+exe.wstring()+L"\"";
  for(const auto& arg:args){
   if(arg.empty()||arg.find(L'"')!=std::wstring::npos||arg.back()==L'\\')return false;
   cmd+=L" \""+arg+L"\"";
  }
  SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
  Handle input,errors;
  if(!CreatePipe(&input.h,&pipe.h,&sa,0)||!SetHandleInformation(pipe.h,HANDLE_FLAG_INHERIT,0))return false;
  errors.h=CreateFileW(log.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ,&sa,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(errors.h==INVALID_HANDLE_VALUE)return false;
  STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);
  si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
  si.StartupInfo.hStdInput=input.h;
  si.StartupInfo.hStdOutput=si.StartupInfo.hStdError=errors.h;
  SIZE_T size=0;
  InitializeProcThreadAttributeList(nullptr,1,0,&size);
  std::vector<unsigned char> bytes(size);
  si.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(bytes.data());
  if(!InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&size))return false;
  HANDLE allowed[]={input.h,errors.h};
  PROCESS_INFORMATION pi{};
  bool ok=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
    allowed,sizeof(allowed),nullptr,nullptr)&&CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,
    TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&si.StartupInfo,&pi);
  DeleteProcThreadAttributeList(si.lpAttributeList);
  if(!ok)return false;
  CloseHandle(pi.hThread);process.h=pi.hProcess;
  return true;
 }
 bool send(const std::vector<unsigned char>& frame){
  DWORD sent=0;
  return WriteFile(pipe.h,frame.data(),DWORD(frame.size()),&sent,nullptr)&&sent==frame.size();
 }
 bool finish(const std::atomic<bool>& cancel){
  pipe.close();
  while(WaitForSingleObject(process.h,100)==WAIT_TIMEOUT){
   if(cancel){TerminateProcess(process.h,1);WaitForSingleObject(process.h,5000);return false;}
  }
  DWORD code=1;
  return GetExitCodeProcess(process.h,&code)&&code==0;
 }
 ~Process(){
  pipe.close();
  if(process.h&&WaitForSingleObject(process.h,0)==WAIT_TIMEOUT)TerminateProcess(process.h,1);
 }
};
}
