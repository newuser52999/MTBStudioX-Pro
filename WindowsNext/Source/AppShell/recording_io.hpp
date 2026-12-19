#pragma once
#include "recording_space.hpp"
#include <cstdio>
#include <fstream>

namespace mtb::app {
// Optional progress and cancellation for a running import, called on the
// import's own thread. progress(fraction) receives 0..1 across the whole job;
// returning false stops it, and the staging files are removed as on any failure.
struct ImportControl {
 std::function<bool(double)> progress;
 AvailableBytes available_bytes;
 bool report(double fraction)const{return !progress||progress(fraction);}
};
// Maps one stage's 0..1 onto its share of the whole job.
struct ImportSpan {
 const ImportControl* control=nullptr;
 double from=0,to=1;
 bool report(double fraction)const{
  return !control||control->report(from+(to-from)*(fraction<0?0:(fraction>1?1:fraction)));
 }
};

inline bool recording_hash(const std::filesystem::path& file,std::string& fingerprint,ImportSpan span={}){
 std::ifstream input(file,std::ios::binary);
 if(!input)return false;
 std::error_code ec;
 const auto total=std::filesystem::file_size(file,ec);
 std::uint64_t hash=14695981039346656037ull,done=0;
 char chunk[32768];
 unsigned beat=0;
 while(input.read(chunk,sizeof(chunk))||input.gcount()){
  for(std::streamsize i=0;i<input.gcount();++i){
   hash^=static_cast<unsigned char>(chunk[i]);
   hash*=1099511628211ull;
  }
  done+=static_cast<std::uint64_t>(input.gcount());
  if(++beat%64==0&&!span.report(ec||!total?0:double(done)/double(total)))return false;
 }
 if(input.bad()||!input.eof())return false;
 char text[32]{};
 std::snprintf(text,sizeof(text),"fnv1a64:%016llx",static_cast<unsigned long long>(hash));
 fingerprint=text;
 return true;
}
}
