#include "mtbx/hi/appcontainer_launcher.hpp"
#include <algorithm>
#include <cstddef>
#include <cwctype>
#include <filesystem>
#include <limits>
#include <map>
#include <cwchar>
#include <memory>
#include <utility>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <userenv.h>
#include <aclapi.h>
#include <sddl.h>
#endif
namespace mtbx::hi::appcontainer {\nnamespace {
bool equal_folded(const std::wstring& a,const std::wstring& b) noexcept {
 if(a.size()!=b.size())return false;
 for(std::size_t i=0;i<a.size();++i){
  wchar_t x=a[i],y=b[i];
  if(x>=L'a'&&x<=L'z')x=static_cast<wchar_t>(x-(L'a'-L'A'));
  if(y>=L'a'&&y<=L'z')y=static_cast<wchar_t>(y-(L'a'-L'A'));
  if(x!=y)return false;
 }
 return true;
}
bool allowed_environment_name(const std::wstring& name) noexcept {
 static const wchar_t* const allowed[]={
  L"PATH",L"INCLUDE",L"LIB",L"LIBPATH",L"VCToolsInstallDir",L"VCINSTALLDIR",
  L"WindowsSdkDir",L"WindowsSDKVersion",L"CMAKE_PREFIX_PATH",L"CMAKE_GENERATOR",
  L"NUMBER_OF_PROCESSORS",L"SYSTEMROOT",L"WINDIR",L"TEMP",L"TMP"
 };
 for(const auto* item:allowed)if(equal_folded(name,item))return true;
 return false;
}
}
bool build_environment_block(const std::vector<EnvironmentVariable>& variables,
 std::vector<wchar_t>& output) noexcept {
 try {
  if(variables.size()>32u)return false;
  std::vector<EnvironmentVariable> sorted=variables;
  for(std::size_t i=0;i<sorted.size();++i){
   const auto& v=sorted[i];
   if(v.name.empty()||v.name.size()>128u||v.value.size()>8192u||
      v.name.find(L'=')!=std::wstring::npos||v.name.find(L'\\0')!=std::wstring::npos||
      v.value.find(L'\\0')!=std::wstring::npos||!allowed_environment_name(v.name))return false;
   for(std::size_t j=0;j<i;++j)if(equal_folded(v.name,sorted[j].name))return false;
  }
  const auto less=[](const EnvironmentVariable& a,const EnvironmentVariable& b){
   const auto n=std::min(a.name.size(),b.name.size());
   for(std::size_t i=0;i<n;++i){
    wchar_t x=a.name[i],y=b.name[i];
    if(x>=L'a'&&x<=L'z')x=static_cast<wchar_t>(x-(L'a'-L'A'));
    if(y>=L'a'&&y<=L'z')y=static_cast<wchar_t>(y-(L'a'-L'A'));
    if(x!=y)return x<y;
   }
   return a.name.size()<b.name.size();
  };
  std::sort(sorted.begin(),sorted.end(),less);
  std::vector<wchar_t> block;block.reserve(2u);
  for(const auto& v:sorted){
   const std::size_t needed=v.name.size()+1u+v.value.size()+1u;
   if(needed>32767u||block.size()>32767u-needed)return false;
   block.insert(block.end(),v.name.begin(),v.name.end());block.push_back(L'=');
   block.insert(block.end(),v.value.begin(),v.value.end());block.push_back(L'\\0');
  }
  if(block.size()>32765u)return false;
  block.push_back(L'\\0');
  if(sorted.empty())block.push_back(L'\\0');
  output=std::move(block);return true;
 } catch(...) {return false;}
}

namespace {
Result fail(Status s,const wchar_t* message,DWORD error=0u){Result r{};r.status=s;r.message=message;r.native_error=error;return r;}
#if defined(_WIN32)
struct LocalMem { void* p{nullptr};~LocalMem(){if(p)LocalFree(p);} };
struct Handle { HANDLE h{nullptr};~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);} };
struct Profile { std::wstring name;PSID sid{nullptr};bool created{false};~Profile(){if(sid)FreeSid(sid);if(created)DeleteAppContainerProfile(name.c_str());} };
class AclGrant {
public:
 ~AclGrant(){restore();}
 bool apply(const std::wstring& path,PSID sid,DWORD rights, DWORD inheritance) noexcept {
  PSECURITY_DESCRIPTOR descriptor=nullptr;PACL old_acl=nullptr;
  const auto get=GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()),SE_FILE_OBJECT,
   DACL_SECURITY_INFORMATION,nullptr,nullptr,&old_acl,nullptr,&descriptor);
  if(get!=ERROR_SUCCESS)return false;
  descriptor_=descriptor;path_=path;old_acl_=old_acl;
  EXPLICIT_ACCESSW entry{};entry.grfAccessPermissions=rights;entry.grfAccessMode=GRANT_ACCESS;
  entry.grfInheritance=inheritance;entry.Trustee.TrusteeForm=TRUSTEE_IS_SID;
  entry.Trustee.TrusteeType=TRUSTEE_IS_GROUP;entry.Trustee.ptstrName=static_cast<LPWSTR>(sid);
  PACL updated=nullptr;
  const auto build=SetEntriesInAclW(1u,&entry,old_acl_,&updated);
  if(build!=ERROR_SUCCESS)return false;
  const auto set=SetNamedSecurityInfoW(const_cast<LPWSTR>(path_.c_str()),SE_FILE_OBJECT,
   DACL_SECURITY_INFORMATION,nullptr,nullptr,updated,nullptr);
  LocalFree(updated);
  if(set!=ERROR_SUCCESS)return false;
  active_=true;return true;
 }
 void restore() noexcept {
  if(descriptor_){
   if(active_)SetNamedSecurityInfoW(const_cast<LPWSTR>(path_.c_str()),SE_FILE_OBJECT,
    DACL_SECURITY_INFORMATION,nullptr,nullptr,old_acl_,nullptr);
   LocalFree(descriptor_);descriptor_=nullptr;old_acl_=nullptr;active_=false;
  }
 }
private:
 std::wstring path_;PSECURITY_DESCRIPTOR descriptor_{nullptr};PACL old_acl_{nullptr};bool active_{false};
};
bool safe_profile_name(const std::wstring& s) noexcept {
 if(s.empty()||s.size()>64u)return false;
 for(wchar_t c:s)if(!((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'.'||c==L'-'||c==L'_'))return false;
 return true;
}
bool within_or_equal(const std::filesystem::path& root,const std::filesystem::path& child) {
 const auto relative=child.lexically_relative(root);
 if(relative.empty())return child==root;
 if(relative.is_absolute())return false;
 const auto first=relative.begin();
 return first==relative.end()||*first!=std::filesystem::path(L"..");
}
std::wstring quote(const std::wstring& arg) {
 std::wstring out=L"\"";std::size_t slashes=0;
 for(wchar_t c:arg){
  if(c==L'\\'){++slashes;continue;}
  if(c==L'"'){out.append(slashes*2u+1u,L'\\');out.push_back(c);slashes=0;continue;}
  out.append(slashes,L'\\');slashes=0;out.push_back(c);
 }
 out.append(slashes*2u,L'\\');out.push_back(L'"');return out;
}
#endif
}
bool validate_request(const Request& r) noexcept {
 if(r.workspace_root.empty()||r.executable_relative_path.empty()||
    r.profile_name.empty()||r.timeout_ms==0u||r.timeout_ms>3600000u||
    r.arguments.size()>128u||!windows_job::validate_limits(r.limits))return false;
 for(const auto& v:r.environment)
  if(equal_folded(v.name,L"SYSTEMROOT")||equal_folded(v.name,L"WINDIR")||
     equal_folded(v.name,L"TEMP")||equal_folded(v.name,L"TMP"))return false;
 std::vector<wchar_t> checked_environment;
 if(!build_environment_block(r.environment,checked_environment))return false;
 for(const auto& a:r.arguments)if(a.size()>32768u||a.find(L'\0')!=std::wstring::npos)return false;
for(wchar_t c:r.profile_name)if(!((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||
   (c>=L'0'&&c<=L'9')||c==L'.'||c==L'-'||c==L'_'))return false;
 return r.profile_name.size()<=64u&&
  !std::filesystem::path(r.executable_relative_path).is_absolute()&&
  !std::filesystem::path(r.working_directory_relative_path).is_absolute();
}
Result execute(const Request& r) noexcept {
 if(!r.explicitly_approved)return fail(Status::ApprovalRequired,L"explicit experiment approval is required");
 if(!r.workspace_is_disposable)return fail(Status::NotDisposable,L"workspace must be explicitly designated disposable");
 if(!validate_request(r))return fail(Status::InvalidRequest,L"request is invalid or outside bounded policy");
#if defined(_WIN32)
 try {
  std::error_code ec;
  const auto root=std::filesystem::canonical(r.workspace_root,ec);
  if(ec||!std::filesystem::is_directory(root))return fail(Status::InvalidRequest,L"workspace must be an existing canonical directory");
  const auto exe=std::filesystem::canonical(root/std::filesystem::path(r.executable_relative_path),ec);
  if(ec||exe==root||!within_or_equal(root,exe)||!std::filesystem::is_regular_file(exe))return fail(Status::InvalidRequest,L"executable must be an existing file inside workspace");
  const auto cwd=std::filesystem::canonical(root/std::filesystem::path(r.working_directory_relative_path),ec);
  if(ec||!within_or_equal(root,cwd)||!std::filesystem::is_directory(cwd))return fail(Status::InvalidRequest,L"working directory must remain inside workspace");
  Profile profile{};profile.name=r.profile_name;
  HRESULT hr=CreateAppContainerProfile(profile.name.c_str(),L"MTBStudioX Pro isolated experiment",
   L"Temporary least-privilege profile for one approved experiment",nullptr,0u,&profile.sid);
  if(SUCCEEDED(hr))profile.created=true;
  else if(hr==HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)){
   hr=DeriveAppContainerSidFromAppContainerName(profile.name.c_str(),&profile.sid);
  }
  if(FAILED(hr)||!profile.sid)return fail(Status::ProfileFailed,L"could not create or derive AppContainer profile",static_cast<DWORD>(HRESULT_CODE(hr)));
  AclGrant workspace_acl{};
  if(!workspace_acl.apply(root.wstring(),profile.sid,FILE_ALL_ACCESS,
    CONTAINER_INHERIT_ACE|OBJECT_INHERIT_ACE))
   return fail(Status::WorkspaceAclFailed,L"could not grant temporary AppContainer workspace access",GetLastError());
  AclGrant executable_acl{};
  if(!executable_acl.apply(exe.wstring(),profile.sid,FILE_GENERIC_READ|FILE_GENERIC_EXECUTE,NO_INHERITANCE))
   return fail(Status::ExecutableAclFailed,L"could not grant AppContainer executable read/execute access",GetLastError());
  windows_job::JobController job{};
  if(job.create(r.limits)!=windows_job::Status::Ok)return fail(Status::JobSetupFailed,L"could not configure Windows Job Object");
  SIZE_T attribute_bytes=0u;
  InitializeProcThreadAttributeList(nullptr,1u,0u,&attribute_bytes);
  if(attribute_bytes==0u)return fail(Status::AttributeSetupFailed,L"could not size process attribute list",GetLastError());
  auto* attributes=static_cast<PPROC_THREAD_ATTRIBUTE_LIST>(HeapAlloc(GetProcessHeap(),0u,attribute_bytes));
  if(!attributes)return fail(Status::AttributeSetupFailed,L"could not allocate process attribute list",GetLastError());
  if(!InitializeProcThreadAttributeList(attributes,1u,0u,&attribute_bytes)){
   const DWORD e=GetLastError();HeapFree(GetProcessHeap(),0u,attributes);
   return fail(Status::AttributeSetupFailed,L"could not initialize process attribute list",e);
  }
  SECURITY_CAPABILITIES security{};security.AppContainerSid=profile.sid;
  if(!UpdateProcThreadAttribute(attributes,0u,PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES,
    &security,sizeof(security),nullptr,nullptr)){
   const DWORD e=GetLastError();DeleteProcThreadAttributeList(attributes);HeapFree(GetProcessHeap(),0u,attributes);
   return fail(Status::AttributeSetupFailed,L"could not apply AppContainer security capabilities",e);
  }
  STARTUPINFOEXW startup{};startup.StartupInfo.cb=sizeof(startup);startup.lpAttributeList=attributes;
  std::vector<wchar_t> windows_directory(32768u,L'\\0');
  const UINT windows_length=GetWindowsDirectoryW(windows_directory.data(),static_cast<UINT>(windows_directory.size()));
  if(windows_length==0u||windows_length>=windows_directory.size()){
   DeleteProcThreadAttributeList(attributes);HeapFree(GetProcessHeap(),0u,attributes);
   return fail(Status::ProcessCreateFailed,L"could not resolve Windows system directory",GetLastError());
  }
  const std::wstring system_root(windows_directory.data(),windows_length);
  std::vector<EnvironmentVariable> environment=r.environment;
  environment.push_back({L"SystemRoot",system_root});
  environment.push_back({L"WINDIR",system_root});
  environment.push_back({L"TEMP",root.wstring()});
  environment.push_back({L"TMP",root.wstring()});
  std::vector<wchar_t> environment_block;
  if(!build_environment_block(environment,environment_block)){
   DeleteProcThreadAttributeList(attributes);HeapFree(GetProcessHeap(),0u,attributes);
   return fail(Status::InvalidRequest,L"could not construct bounded child environment");
  }
  std::wstring command=quote(exe.wstring());
  for(const auto& arg:r.arguments){command.push_back(L' ');command+=quote(arg);}
  if(command.size()>32767u){
   DeleteProcThreadAttributeList(attributes);HeapFree(GetProcessHeap(),0u,attributes);
   return fail(Status::InvalidRequest,L"command line exceeds Windows limit");
  }
  std::vector<wchar_t> mutable_command(command.begin(),command.end());mutable_command.push_back(L'\0');
  PROCESS_INFORMATION pi{};
  const BOOL created=CreateProcessW(exe.c_str(),mutable_command.data(),nullptr,nullptr,FALSE,
   CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT|CREATE_UNICODE_ENVIRONMENT|CREATE_NO_WINDOW,
   environment_block.data(),cwd.c_str(),&startup.StartupInfo,&pi);
  const DWORD create_error=created?0u:GetLastError();
  DeleteProcThreadAttributeList(attributes);HeapFree(GetProcessHeap(),0u,attributes);
  if(!created)return fail(Status::ProcessCreateFailed,L"AppContainer process creation failed",create_error);
  Handle process{pi.hProcess},thread{pi.hThread};
  if(job.assign_suspended_process(process.h)!=windows_job::Status::Ok){
   job.terminate(0x4d544201u);return fail(Status::JobAssignFailed,L"process could not be assigned to Job Object");
  }
  const DWORD resumed=ResumeThread(thread.h);
  if(resumed==static_cast<DWORD>(-1)){
   const DWORD e=GetLastError();job.terminate(0x4d544202u);
   return fail(Status::ResumeFailed,L"could not resume assigned process",e);
  }
  const DWORD waited=WaitForSingleObject(process.h,r.timeout_ms);
  if(waited==WAIT_TIMEOUT){job.terminate(0x4d544203u);WaitForSingleObject(process.h,5000u);
   return fail(Status::TimedOut,L"experiment exceeded its approved wall-time limit",WAIT_TIMEOUT);}
  if(waited!=WAIT_OBJECT_0){const DWORD e=GetLastError();job.terminate(0x4d544204u);
   return fail(Status::WaitFailed,L"waiting for experiment process failed",e);}
  DWORD exit_code=0u;if(!GetExitCodeProcess(process.h,&exit_code))
   return fail(Status::ExitCodeFailed,L"could not read experiment exit code",GetLastError());
  Result result{};result.status=Status::Completed;result.exit_code=exit_code;
  result.message=exit_code==0u?L"AppContainer experiment completed":L"AppContainer experiment returned a non-zero exit code";
  return result;
 } catch(...) {return fail(Status::InvalidRequest,L"filesystem or process setup raised an exception");}
#else
 return fail(Status::PlatformUnsupported,L"Windows AppContainer execution is unavailable on this platform");
#endif
}
const wchar_t* status_name(Status s) noexcept {
 switch(s){case Status::Completed:return L"Completed";case Status::InvalidRequest:return L"InvalidRequest";
 case Status::ApprovalRequired:return L"ApprovalRequired";case Status::NotDisposable:return L"NotDisposable";
 case Status::PlatformUnsupported:return L"PlatformUnsupported";case Status::ProfileFailed:return L"ProfileFailed";
 case Status::WorkspaceAclFailed:return L"WorkspaceAclFailed";case Status::ExecutableAclFailed:return L"ExecutableAclFailed";
 case Status::JobSetupFailed:return L"JobSetupFailed";case Status::AttributeSetupFailed:return L"AttributeSetupFailed";
 case Status::ProcessCreateFailed:return L"ProcessCreateFailed";case Status::JobAssignFailed:return L"JobAssignFailed";
 case Status::ResumeFailed:return L"ResumeFailed";case Status::TimedOut:return L"TimedOut";
 case Status::WaitFailed:return L"WaitFailed";case Status::ExitCodeFailed:return L"ExitCodeFailed";}
 return L"InvalidRequest";
}
}
