#pragma once
#include "../Core/mtb_fnv1a.hpp"
#include "recording_space.hpp"
#include <cstdio>
#include <fstream>
#include <vector>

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
 mtb::hash::Fnv1a64 hash;std::uint64_t done=0;
 std::vector<char> chunk(32768);   // heap: hashing runs on a worker thread
 unsigned beat=0;
 while(input.read(chunk.data(),static_cast<std::streamsize>(chunk.size()))||input.gcount()){
  hash.add(std::span<const char>(chunk.data(),static_cast<std::size_t>(input.gcount())));
  done+=static_cast<std::uint64_t>(input.gcount());
  if(++beat%64==0&&!span.report(ec||!total?0:double(done)/double(total)))return false;
 }
 if(input.bad()||!input.eof())return false;
 fingerprint=mtb::hash::fnv1a64_text(hash.value());
 return true;
}
}
