#pragma once
// Byte comparison and side copies of damaged or interrupted project snapshots.
// Filesystem only (no session types), so it builds and is tested on any platform.
#include "project_snapshot_names.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace mtb::sim_make::project_file_detail {
inline bool identical_files(const std::filesystem::path& left,const std::filesystem::path& right){
 // Different sizes can never match; skip reading two large files to learn that.
 std::error_code left_ec,right_ec;
 const auto left_size=std::filesystem::file_size(left,left_ec);
 const auto right_size=std::filesystem::file_size(right,right_ec);
 if(!left_ec&&!right_ec&&left_size!=right_size)return false;
 std::ifstream a(left,std::ios::binary),b(right,std::ios::binary);
 if(!a||!b)return false;
 char x[8192],y[8192];
 do{
  a.read(x,sizeof x);
  b.read(y,sizeof y);
  if(a.bad()||b.bad()||a.gcount()!=b.gcount()||!std::equal(x,x+a.gcount(),y))return false;
 }while(a&&b);
 return a.eof()&&b.eof();
}

// Keep damaged primaries and unpublished writes outside the backup chain. Never replace
// a previous damaged copy and never remove the original on a copy error.
// A slot that already holds the same bytes counts as preserved, so a save that keeps
// failing after the copy (a file locked by another program, say) does not fill all
// slots with duplicates and then refuse every later save.
inline bool preserve_snapshot(const std::filesystem::path& path,bool interrupted=false){
 for(unsigned i=1;i<=preserved_slots;++i){
  std::error_code ec;
  auto copy=path;
  if(interrupted)copy=interrupted_path(path,i);
  else copy+=".damaged."+std::to_string(i);
  if(std::filesystem::is_regular_file(copy,ec)&&identical_files(path,copy))return true;
  ec.clear();
  const bool slot_was_free=!std::filesystem::exists(std::filesystem::symlink_status(copy,ec))&&!ec;
  ec.clear();
  if(std::filesystem::copy_file(path,copy,std::filesystem::copy_options::none,ec)){
   if(identical_files(path,copy))return true;
   // Our own copy does not match: remove it so it cannot pass for a preserved snapshot.
   std::error_code remove_ec;
   std::filesystem::remove(copy,remove_ec);
   return false;
  }
  if(ec!=std::errc::file_exists){
   // A failed copy (disk full, say) can leave a partial file in a slot it created.
   if(slot_was_free){std::error_code remove_ec;std::filesystem::remove(copy,remove_ec);}
   return false;
  }
 }
 return false;
}
}
