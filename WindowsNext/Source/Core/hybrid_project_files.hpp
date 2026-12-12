#pragma once
#include "hybrid_project_persistence.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <cstdio>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::sim_make {
namespace project_file_detail {
inline bool replace_file(const std::filesystem::path& from,const std::filesystem::path& to) {
#ifdef _WIN32
 return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 std::error_code ec;std::filesystem::rename(from,to,ec);return !ec;
#endif
}
inline bool rotate_backups(const std::filesystem::path& target,unsigned count) {
 if(!count)return true;
 std::error_code ec;
 for(unsigned i=count;i>1;--i){
  auto dst=target;dst+=L".bak"+std::to_wstring(i);
  auto src=target;src+=L".bak"+std::to_wstring(i-1);
  std::filesystem::remove(dst,ec);ec.clear();
  if(std::filesystem::exists(src,ec)){ec.clear();std::filesystem::rename(src,dst,ec);if(ec)return false;}
 }
 auto first=target;first+=L".bak1";
 std::filesystem::remove(first,ec);ec.clear();
 if(std::filesystem::exists(target,ec)){
  ec.clear();std::filesystem::copy_file(target,first,std::filesystem::copy_options::overwrite_existing,ec);
  if(ec)return false;
 }
 return true;
}
}

inline bool save_project_file(const std::filesystem::path& target,
                              const HybridProjectSession& session,unsigned backup_count=3) {
 if(target.empty()||!session.open()||backup_count>20)return false;
 std::error_code ec;
 auto parent=target.parent_path();
 if(!parent.empty())std::filesystem::create_directories(parent,ec);
 if(ec)return false;
 auto temp=target;temp+=L".tmp";
 {
  std::ofstream out(temp,std::ios::binary|std::ios::trunc);
  if(!out)return false;
  if(!save_project(out,session)){out.close();std::filesystem::remove(temp,ec);return false;}
  out.flush();if(!out){out.close();std::filesystem::remove(temp,ec);return false;}
 }
 if(!project_file_detail::rotate_backups(target,backup_count)){std::filesystem::remove(temp,ec);return false;}
 if(!project_file_detail::replace_file(temp,target)){std::filesystem::remove(temp,ec);return false;}
 return true;
}

inline bool load_project_file(const std::filesystem::path& source,HybridProjectSession& destination,
                              std::uintmax_t max_bytes=64ull*1024ull*1024ull) {
 if(source.empty()||!max_bytes)return false;
 std::error_code ec;auto size=std::filesystem::file_size(source,ec);
 if(ec||size>max_bytes)return false;
 std::ifstream in(source,std::ios::binary);if(!in)return false;
 return load_project(in,destination);
}

} // namespace mtb::sim_make