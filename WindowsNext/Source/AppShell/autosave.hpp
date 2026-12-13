#pragma once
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
}
