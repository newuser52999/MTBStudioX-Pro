#pragma once
#include <algorithm>
#if defined(_WIN32) || defined(__linux__)
#include "recording_recovery.hpp"
#endif
#include "../Core/project_snapshot_names.hpp"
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

// A directly selected recovery file belongs to the original project. Never
// let the timer or close handler treat a backup as the writable primary.
inline std::filesystem::path recovery_owner(std::filesystem::path file){
 using namespace sim_make::project_file_detail;
 auto strip=[&](const std::string& suffix){
  auto name=file.filename().native();
  if(name.size()<=suffix.size())return false;
  const auto first=name.size()-suffix.size();
  for(std::size_t i=0;i<suffix.size();++i){
   auto c=name[first+i];
   if(c>='A'&&c<='Z')c+='a'-'A';
   if(c!=suffix[i])return false;
  }
  name.resize(first);
  file.replace_filename(name);
  return true;
 };
 bool staging=strip(".tmp");
 if(!staging)for(unsigned i=1;i<=preserved_slots;++i)
  if(strip(".tmp"+interrupted_suffix(i))){staging=true;break;}
 if(!staging)for(unsigned i=1;i<=project_backups;++i)
  if(strip(".bak"+std::to_string(i)))break;
 strip(".autosave.mtbx");
 return file;
}

struct RecoveryCopy {
 std::filesystem::path path;
 std::filesystem::file_time_type modified;
};

enum class RecoveryScope { All, Autosave, Manual };

inline std::vector<RecoveryCopy> recovery_copies(const std::filesystem::path& primary,
                                                 RecoveryScope scope=RecoveryScope::All){
 std::vector<RecoveryCopy> copies;
 if(primary.empty())return copies;
 auto add=[&](const std::filesystem::path& path){
  std::error_code ec;
  if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(path,ec))||ec)return;
  const auto time=std::filesystem::last_write_time(path,ec);
  if(!ec)copies.push_back({path,time});
 };
 auto chain=[&](const std::filesystem::path& path,unsigned count){
  sim_make::project_file_detail::visit_interrupted(path,add);
  for(unsigned i=1;i<=count;++i){
   auto backup=path;backup+=".bak"+std::to_string(i);add(backup);
  }
 };
 if(scope!=RecoveryScope::Manual){
  const auto checkpoint=autosave_path(primary);
  add(checkpoint);
  chain(checkpoint,autosave_backups);
 }
 if(scope!=RecoveryScope::Autosave)chain(primary,project_backups);
 std::stable_sort(copies.begin(),copies.end(),[](const auto& a,const auto& b){
  return a.modified>b.modified;
 });
 return copies;
}

template<class Loader>
std::filesystem::path restore_copy(const std::vector<RecoveryCopy>& copies,Loader load){
 for(const auto& copy:copies){
  if(load(copy.path))return copy.path;
#if defined(_WIN32) || defined(__linux__)
  // Only the explicit fallback path may finish an interrupted recording.
  // Merely listing recovery candidates does not touch the filesystem.
  if(recording_detail::restore_recording(copy.path,recovery_owner(copy.path),load))return copy.path;
#endif
 }
 return {};
}

// The loader must leave the current session intact on failure.
template<class Loader>
std::filesystem::path recover_project_backup(const std::filesystem::path& project,Loader load){
 return restore_copy(recovery_copies(project,RecoveryScope::Manual),load);
}
template<class Loader>
std::filesystem::path recover_autosave(const std::filesystem::path& project,Loader load){
 return restore_copy(recovery_copies(project,RecoveryScope::Autosave),load);
}
}
