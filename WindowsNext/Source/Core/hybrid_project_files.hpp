#pragma once
#include "hybrid_project_persistence.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <cstdio>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::sim_make {
namespace project_file_detail {
inline std::filesystem::path suffixed_path(const std::filesystem::path& base,const std::string& suffix) {
 auto result=base;
 result+=suffix;
 return result;
}
inline bool check_regular_file(const std::filesystem::path& path,bool& exists_out) {
 std::error_code ec;
 const bool found=std::filesystem::exists(path,ec);
 if(ec)return false;
 if(!found){exists_out=false;return true;}
 const bool regular=std::filesystem::is_regular_file(path,ec);
 if(ec||!regular)return false;
 exists_out=true;
 return true;
}
inline void remove_if_possible(const std::filesystem::path& path) {
 std::error_code ec;
 std::filesystem::remove(path,ec);
}
inline void remove_staging_file(const std::filesystem::path& path) {
 std::error_code ec;
 if(!std::filesystem::exists(path,ec)||ec)return;
 std::filesystem::permissions(path,std::filesystem::perms::owner_write,std::filesystem::perm_options::add,ec);
 ec.clear();
 std::filesystem::remove(path,ec);
}
inline bool remove_existing_regular_file(const std::filesystem::path& path) {
 bool exists=false;
 if(!check_regular_file(path,exists))return false;
 if(!exists)return true;
 std::error_code ec;
 std::filesystem::permissions(path,std::filesystem::perms::owner_write,std::filesystem::perm_options::add,ec);
 ec.clear();
 std::filesystem::remove(path,ec);
 return !ec;
}
inline bool replace_file(const std::filesystem::path& from,const std::filesystem::path& to) {
#ifdef _WIN32
 return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 std::error_code ec;std::filesystem::rename(from,to,ec);return !ec;
#endif
}
inline bool write_verified_temp(const std::filesystem::path& temp,const HybridProjectSession& session) {
 if(!remove_existing_regular_file(temp))return false;
 {
  std::ofstream out(temp,std::ios::binary|std::ios::trunc);
  if(!out||!out.is_open())return false;
  if(!save_project(out,session)){
   out.close();
   remove_staging_file(temp);
   return false;
  }
  out.flush();
  const bool flushed=static_cast<bool>(out);
  out.close();
  if(!flushed||out.fail()){
   remove_staging_file(temp);
   return false;
  }
 }
 std::error_code ec;
 if(!std::filesystem::is_regular_file(temp,ec)||ec){
  remove_staging_file(temp);
  return false;
 }
 const auto temp_size=std::filesystem::file_size(temp,ec);
 if(ec||temp_size==0){
  remove_staging_file(temp);
  return false;
 }
 return true;
}

struct BackupRotationTransaction {
 std::filesystem::path target;
 unsigned count=0;
 std::filesystem::path staged_copy;
 std::filesystem::path evicted_backup;
 std::vector<std::pair<std::filesystem::path,std::filesystem::path>> moves;
 bool active=false;
 bool has_staged_copy=false;
 bool has_evicted=false;

 bool move_tracked(const std::filesystem::path& from,const std::filesystem::path& to) {
  std::error_code ec;
  std::filesystem::rename(from,to,ec);
  if(ec)return false;
  moves.emplace_back(from,to);
  return true;
 }
 bool stage_and_rotate() {
  if(!count)return true;
  bool target_exists=false;
  if(!check_regular_file(target,target_exists))return false;
  if(!target_exists)return true;
  staged_copy=suffixed_path(target,".bak.tmp");
  evicted_backup=suffixed_path(target,".bak.evicting");
  if(!remove_existing_regular_file(staged_copy)||!remove_existing_regular_file(evicted_backup))return false;
  std::error_code ec;
  const auto expected_size=std::filesystem::file_size(target,ec);
  if(ec)return false;
  if(!std::filesystem::copy_file(target,staged_copy,std::filesystem::copy_options::overwrite_existing,ec)||ec){
   remove_staging_file(staged_copy);
   return false;
  }
  has_staged_copy=true;
  const auto copied_size=std::filesystem::file_size(staged_copy,ec);
  if(ec||copied_size!=expected_size){
   remove_staging_file(staged_copy);
   has_staged_copy=false;
   return false;
  }
  active=true;
  for(unsigned i=count;i>1;--i){
   const auto dst=suffixed_path(target,".bak"+std::to_string(i));
   const auto src=suffixed_path(target,".bak"+std::to_string(i-1));
   bool src_exists=false;
   if(!check_regular_file(src,src_exists)){rollback();return false;}
   if(!src_exists)continue;
   bool dst_exists=false;
   if(!check_regular_file(dst,dst_exists)){rollback();return false;}
   if(dst_exists){
    if(i!=count||has_evicted){rollback();return false;}
    if(!move_tracked(dst,evicted_backup)){rollback();return false;}
    has_evicted=true;
   }
   if(!move_tracked(src,dst)){rollback();return false;}
  }
  const auto first=suffixed_path(target,".bak1");
  bool first_exists=false;
  if(!check_regular_file(first,first_exists)){rollback();return false;}
  if(first_exists){
   if(count!=1||has_evicted){rollback();return false;}
   if(!move_tracked(first,evicted_backup)){rollback();return false;}
   has_evicted=true;
  }
  if(!move_tracked(staged_copy,first)){rollback();return false;}
  return true;
 }
 void rollback() {
  for(auto it=moves.rbegin();it!=moves.rend();++it){
   std::error_code ec;
   std::filesystem::rename(it->second,it->first,ec);
  }
  moves.clear();
  if(has_staged_copy){
   remove_staging_file(staged_copy);
   has_staged_copy=false;
  }
  has_evicted=false;
  active=false;
 }
 void commit() {
  moves.clear();
  has_staged_copy=false;
  if(has_evicted){
   remove_staging_file(evicted_backup);
   has_evicted=false;
  }
  active=false;
 }
};

inline bool rotate_backups(const std::filesystem::path& target,unsigned count) {
 BackupRotationTransaction tx{target,count};
 if(!tx.stage_and_rotate())return false;
 tx.commit();
 return true;
}
}

inline bool save_project_file(const std::filesystem::path& target,
                              const HybridProjectSession& session,unsigned backup_count=3) {
 if(target.empty()||!session.open()||backup_count>20)return false;
 bool target_exists=false;
 if(!project_file_detail::check_regular_file(target,target_exists))return false;
 std::error_code ec;
 const auto parent=target.parent_path();
 if(!parent.empty()){
  std::filesystem::create_directories(parent,ec);
  if(ec)return false;
 }
 const auto temp=project_file_detail::suffixed_path(target,".tmp");
 if(!project_file_detail::write_verified_temp(temp,session))return false;
 project_file_detail::BackupRotationTransaction backup_tx{target,backup_count};
 if(!backup_tx.stage_and_rotate()){
  project_file_detail::remove_staging_file(temp);
  return false;
 }
 if(!project_file_detail::replace_file(temp,target)){
  backup_tx.rollback();
  project_file_detail::remove_staging_file(temp);
  return false;
 }
 backup_tx.commit();
 return true;
}

inline bool load_project_file(const std::filesystem::path& source,HybridProjectSession& destination,
                              std::uintmax_t max_bytes=64ull*1024ull*1024ull) {
 if(source.empty()||!max_bytes)return false;
 bool source_exists=false;
 if(!project_file_detail::check_regular_file(source,source_exists)||!source_exists)return false;
 std::error_code ec;
 const auto size=std::filesystem::file_size(source,ec);
 if(ec||size==0||size>max_bytes)return false;
 std::ifstream in(source,std::ios::binary);
 if(!in||!in.is_open())return false;
 return load_project(in,destination);
}

} // namespace mtb::sim_make