#pragma once
#include "hybrid_project_persistence.hpp"
#include <filesystem>
#include <fstream>
#include <memory>
#include <algorithm>
#include <string>

namespace mtb::sim_make::project_file_detail {
inline constexpr std::uintmax_t project_limit=64ull*1024*1024;

inline bool readable_snapshot(const std::filesystem::path& path){
 std::error_code ec;
 const auto size=std::filesystem::file_size(path,ec);
 if(ec||!size||size>project_limit)return false;
 std::ifstream input(path,std::ios::binary);
 auto scratch=std::make_unique<HybridProjectSession>();
 return input&&load_project(input,*scratch)&&!input.bad();
}

inline bool identical_files(const std::filesystem::path& left,const std::filesystem::path& right){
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

// Keep an unreadable primary outside the good backup chain. Never replace
// a previous damaged copy and never remove the original on a copy error.
inline bool preserve_damaged(const std::filesystem::path& path){
 for(unsigned i=1;i<=20;++i){
  auto copy=path;
  copy+=".damaged."+std::to_string(i);
  std::error_code ec;
  if(std::filesystem::copy_file(path,copy,std::filesystem::copy_options::none,ec))
   return identical_files(path,copy);
  if(ec!=std::errc::file_exists)return false;
 }
 return false;
}
}
