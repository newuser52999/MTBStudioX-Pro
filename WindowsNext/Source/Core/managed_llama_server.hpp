#pragma once

#include "local_ai_startup.hpp"
#include <winsock2.h>
#include <iphlpapi.h>
#include <atomic>
#include <chrono>
#include <cwchar>
#include <string_view>

namespace mtb::ai::startup {

// One instance per child. The executable is fixed relative to the installed
// editor. Neither a project nor a connection profile can select a program.
class ManagedLlamaServer final {
 enum class Listener { Absent, Owned, Busy, Unknown };
 Preferences settings_;
 DWORD port_=0;
 HANDLE job_=nullptr;
 HANDLE process_=nullptr;
 DWORD pid_=0;
 std::atomic<bool> stopped_{false};
 std::wstring error_;

 static std::filesystem::path executable() {
  std::wstring path(32768,L'\0');
  const DWORD length=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
  if(!length||length>=path.size())return {};
  path.resize(length);
  return std::filesystem::path(path).parent_path()/L"LocalAI"/L"llama-server.exe";
 }

 // The server accepts model URLs, other backends, and credentials through
 // its environment. Inherit only Windows runtime settings so an editor
 // launched from a developer shell still performs local-only inference.
 static std::vector<wchar_t> child_environment() {
  std::vector<wchar_t> block;
  for(const auto name:{L"APPDATA",L"LOCALAPPDATA",L"PATH",L"PROGRAMDATA",L"SYSTEMDRIVE",
                       L"SYSTEMROOT",L"TEMP",L"TMP",L"USERPROFILE",L"WINDIR"}){
   const DWORD capacity=GetEnvironmentVariableW(name,nullptr,0);
   if(!capacity)continue;
   std::wstring value(capacity,L'\0');
   const DWORD count=GetEnvironmentVariableW(name,value.data(),capacity);
   if(!count||count>=capacity)continue;
   block.insert(block.end(),name,name+std::wcslen(name));
   block.push_back(L'=');
   block.insert(block.end(),value.begin(),value.begin()+count);
   block.push_back(L'\0');
  }
  if(block.empty())block.push_back(L'\0');
  block.push_back(L'\0');
  return block;
 }

 Listener listener()const {
  DWORD bytes=0;
  if(GetExtendedTcpTable(nullptr,&bytes,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0)!=
     ERROR_INSUFFICIENT_BUFFER)return Listener::Unknown;
  std::vector<DWORD> storage;
  for(int attempt=0;attempt<3;++attempt){
   storage.resize((bytes+sizeof(DWORD)-1)/sizeof(DWORD));
   const auto status=GetExtendedTcpTable(storage.data(),&bytes,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0);
   if(status==ERROR_INSUFFICIENT_BUFFER)continue;
   if(status!=NO_ERROR)return Listener::Unknown;
   const auto table=reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(storage.data());
   bool owned=false;
   for(DWORD i=0;i<table->dwNumEntries;++i){
    const auto& row=table->table[i];
    if(ntohs(static_cast<u_short>(row.dwLocalPort))!=port_)continue;
    if(row.dwLocalAddr==INADDR_ANY)return Listener::Busy;
    if(row.dwLocalAddr!=htonl(INADDR_LOOPBACK))continue;
    if(!pid_||pid_!=row.dwOwningPid)return Listener::Busy;
    owned=true;
   }
   return owned?Listener::Owned:Listener::Absent;
  }
  return Listener::Unknown;
 }

 bool fail(const wchar_t* reason) {
  error_=reason;
  stop();
  return false;
 }

 // Some Windows llama.cpp distributions read narrow argv even though
 // CreateProcessW receives Unicode. Prefer a lossless ASCII path, keeping
 // the server directory as the working directory for DLL resolution.
 static std::wstring model_argument(const std::filesystem::path& file,
                                   const std::filesystem::path& directory) {
  const auto ascii=[](const std::wstring& s){
   return !s.empty()&&std::all_of(s.begin(),s.end(),[](wchar_t c){return c<128;});
  };
  const auto path=file.wstring();
  if(ascii(path)||GetACP()==CP_UTF8)return path;
  std::error_code ec;
  auto relative=file.lexically_relative(directory);
  if(!relative.empty()&&ascii(relative.wstring())&&
     std::filesystem::equivalent(directory/relative,file,ec))return L".\\"+relative.wstring();
  const DWORD capacity=GetShortPathNameW(path.c_str(),nullptr,0);
  if(!capacity)return {};
  std::wstring short_path(capacity,L'\0');
  const auto size=GetShortPathNameW(path.c_str(),short_path.data(),capacity);
  if(!size||size>=capacity)return {};
  short_path.resize(size);
  if(ascii(short_path)&&std::filesystem::equivalent(short_path,file,ec))return short_path;
  return {};
 }

 bool launch() {
  const auto exe=executable();
  const auto model=std::filesystem::u8path(settings_.gguf);
  std::error_code ec;
  if(!std::filesystem::is_regular_file(exe,ec))
   return fail(L"Missing LocalAI\\llama-server.exe beside the editor. Install the server files.");
  if(GetDriveTypeW(model.root_path().c_str())==DRIVE_REMOTE||
     !std::filesystem::is_regular_file(model,ec))
   return fail(L"Choose an existing GGUF file on a local drive.");
  std::ifstream input(model,std::ios::binary);
  char magic[4]{};
  if(!input.read(magic,4)||std::string_view(magic,4)!="GGUF")
   return fail(L"The selected file is not a readable GGUF model.");
  const auto argument=model_argument(model,exe.parent_path());
  if(argument.empty())return fail(L"Use a simple filename such as LocalAI\\model.gguf and select it again.");
  const auto existing=listener();
  if(existing==Listener::Unknown)return fail(L"Could not verify the local port. No server started.");
  if(existing!=Listener::Absent)return fail(L"Port already in use. Change the port or turn off Start llama.cpp.");

  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if(!job_||!SetInformationJobObject(job_,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))
   return fail(L"Windows could not create a job to manage the server.");
  const std::wstring alias(settings_.model.begin(),settings_.model.end());
  // Both paths end in a filename, quotes are forbidden, and the model alias
  // is restricted to simple ASCII. Never use a shell or search PATH.
  auto args=L"\""+exe.wstring()+L"\" --model \""+argument+L"\" --host 127.0.0.1 --port "+
            std::to_wstring(port_)+L" --alias "+alias+L" -c 4096 -np 1 --no-webui";
  STARTUPINFOW info{};
  info.cb=sizeof(info);
  PROCESS_INFORMATION child{};
  if(stopped_)return false;
  auto env=child_environment();
  if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,FALSE,
                     CREATE_SUSPENDED|CREATE_NO_WINDOW|CREATE_UNICODE_ENVIRONMENT,
                     env.data(),exe.parent_path().c_str(),&info,&child))
   return fail(L"Could not launch llama-server.exe. Check its installation.");
  process_=child.hProcess;
  pid_=child.dwProcessId;
  const bool resumed=AssignProcessToJobObject(job_,process_)&&!stopped_&&
                     ResumeThread(child.hThread)!=static_cast<DWORD>(-1);
  CloseHandle(child.hThread);
  if(!resumed){
   TerminateProcess(process_,1);
   return fail(L"Windows could not attach the server to the editor job.");
  }
  return true;
 }

public:
 static std::wstring bundled_model() {
  const auto exe=executable();
  if(exe.empty())return {};
  const auto file=exe.parent_path()/L"model.gguf";
  std::error_code ec;
  return std::filesystem::is_regular_file(file,ec)?file.wstring():std::wstring{};
 }
 explicit ManagedLlamaServer(Preferences settings):settings_(std::move(settings)) {
  std::string host,path;
  std::uint16_t port=0;
  if(settings_.managed()&&settings_.valid()&&
     local_llm_detail::parse_loopback_url(settings_.endpoint,host,port,path)){
   port_=port;
   job_=CreateJobObjectW(nullptr,nullptr);
  }
 }
 ManagedLlamaServer(const ManagedLlamaServer&)=delete;
 ManagedLlamaServer& operator=(const ManagedLlamaServer&)=delete;
 ~ManagedLlamaServer(){
  if(job_)CloseHandle(job_);
  if(process_)CloseHandle(process_);
 }
 void stop()noexcept {
  if(!stopped_.exchange(true)&&job_)TerminateJobObject(job_,0);
 }
 bool alive()const {
  return !stopped_&&process_&&WaitForSingleObject(process_,0)==WAIT_TIMEOUT;
 }
 bool matches(const Preferences& value)const {
  return alive()&&value.endpoint==settings_.endpoint&&value.model==settings_.model&&value.gguf==settings_.gguf;
 }
 const std::wstring& error()const{return error_;}

 // Do not send prompts to a pre-existing listener or to one that replaced
 // the child after it exited.
 LocalHttpResponse exchange(const LocalHttpRequest& request)const {
  if(!alive()||listener()!=Listener::Owned)return {};
  auto response=local_llm_detail::winhttp_loopback_exchange(request);
  return alive()&&listener()==Listener::Owned?response:LocalHttpResponse{};
 }

 // Only the connection worker starts and probes the child. The UI may call
 // stop() concurrently, including while the model is loading.
 bool start() {
  if(!port_)return fail(L"Invalid managed server settings.");
  if(!process_&&!launch())return false;
  using namespace std::chrono_literals;
  const auto deadline=std::chrono::steady_clock::now()+90s;
  const auto health="http://127.0.0.1:"+std::to_string(port_)+"/health";
  while(!stopped_&&std::chrono::steady_clock::now()<deadline){
   if(!alive())return fail(L"llama.cpp exited. Check the GGUF, available memory and server DLLs.");
   const auto state=listener();
   if(state==Listener::Busy)return fail(L"Port conflict. Choose another local port.");
   if(state==Listener::Owned&&exchange({"GET",health,{},1000,16384}).status==200)
    return true;
   WaitForSingleObject(process_,200);
  }
  return fail(L"Model startup timed out. Check the server and available memory.");
 }
};

} // namespace mtb::ai::startup
