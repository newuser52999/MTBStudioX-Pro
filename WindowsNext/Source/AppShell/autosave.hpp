#pragma once
#include <algorithm>
#include <cwctype>
#include <vector>
#include <filesystem>
#include <string>

namespace mtb::app {
inline constexpr unsigned project_backups=3;
inline constexpr unsigned autosave_backups=2;

inline std::filesystem::path autosave_path(std::filesystem::path project) {
 project+=".autosave.mtbx";
 return project;
}

// The loader must leave the current session intact on failure.
template<class Loader>
std::filesystem::path recover_project_backup(const std::filesystem::path& project,Loader load) {
 if(project.empty())return {};
 for(unsigned i=1;i<=project_backups;++i){
  auto backup=project;
  backup+=".bak"+std::to_string(i);
  if(load(backup))return backup;
 }
 return {};
}

template<class Loader>
std::filesystem::path recover_autosave(const std::filesystem::path& project,Loader load) {
 if(project.empty())return {};
 const auto latest=autosave_path(project);
 if(load(latest))return latest;
 for(unsigned i=1;i<=autosave_backups;++i){
  auto backup=latest;
  backup+=".bak"+std::to_string(i);
  if(load(backup))return backup;
 }
 return {};
}

// A directly selected recovery file belongs to the original project. Never
// let the timer or close handler treat a backup as the writable primary.
inline std::filesystem::path recovery_owner(std::filesystem::path file){
 auto strip=[&](const std::wstring& suffix){
  auto name=file.filename().wstring();
  if(name.size()<=suffix.size())return false;
  std::transform(name.begin(),name.end(),name.begin(),[](wchar_t c){return static_cast<wchar_t>(std::towlower(c));});
  if(name.compare(name.size()-suffix.size(),suffix.size(),suffix)!=0)return false;
  file.replace_extension();
  return true;
 };
 if(!strip(L".tmp"))for(unsigned i=1;i<=project_backups;++i)
  if(strip(L".bak"+std::to_wstring(i)))break;
 if(strip(L".autosave.mtbx"))file.replace_extension();
 return file;
}

struct RecoveryCopy {
 std::filesystem::path path;
 std::filesystem::file_time_type modified;
};

inline std::vector<RecoveryCopy> recovery_copies(const std::filesystem::path& primary){
 std::vector<RecoveryCopy> copies;
 if(primary.empty())return copies;
 auto add=[&](const std::filesystem::path& path){
  std::error_code ec;
  if(!std::filesystem::is_regular_file(path,ec)||ec)return;
  const auto time=std::filesystem::last_write_time(path,ec);
  if(!ec)copies.push_back({path,time});
 };
 auto chain=[&](const std::filesystem::path& path,unsigned count){
  auto temp=path;temp+=".tmp";add(temp);
  for(unsigned i=1;i<=count;++i){
   auto backup=path;backup+=".bak"+std::to_string(i);add(backup);
  }
 };
 const auto checkpoint=autosave_path(primary);
 add(checkpoint);
 chain(checkpoint,autosave_backups);
 chain(primary,project_backups);
 std::stable_sort(copies.begin(),copies.end(),[](const auto& a,const auto& b){
  return a.modified>b.modified;
 });
 return copies;
}

template<class Loader>
std::filesystem::path restore_copy(const std::vector<RecoveryCopy>& copies,Loader load){
 for(const auto& copy:copies)if(load(copy.path))return copy.path;
 return {};
}
}
