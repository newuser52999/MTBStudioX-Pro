#pragma once
// Permission to load a project's compiled Blueprints. Compiled graphs are
// native code, so the owner approves them per project. An approval covers one
// exact file (its SHA-256) in one project folder, and is kept in a file on this
// PC, never in the project: a project cannot approve itself, and a changed or
// copied library asks again.
#include "../Core/utf8_path.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace mtb::app::native_trust {

// FIPS 180-4 SHA-256, as 64 lower-case hex digits.
inline std::string sha256(std::string_view data){
 static constexpr std::array<std::uint32_t,64> k={
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 std::array<std::uint32_t,8> h={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 const auto rotate=[](std::uint32_t v,unsigned n){return (v>>n)|(v<<(32U-n));};
 const auto block=[&](const unsigned char* p){
  std::array<std::uint32_t,64> w{};
  for(std::size_t i=0;i<16;++i)w[i]=(std::uint32_t(p[i*4])<<24U)|(std::uint32_t(p[i*4+1])<<16U)|(std::uint32_t(p[i*4+2])<<8U)|std::uint32_t(p[i*4+3]);
  for(std::size_t i=16;i<64;++i)w[i]=w[i-16]+(rotate(w[i-15],7)^rotate(w[i-15],18)^(w[i-15]>>3U))+w[i-7]+(rotate(w[i-2],17)^rotate(w[i-2],19)^(w[i-2]>>10U));
  auto v=h;
  for(std::size_t i=0;i<64;++i){
   const auto a=v[7]+(rotate(v[4],6)^rotate(v[4],11)^rotate(v[4],25))+((v[4]&v[5])^(~v[4]&v[6]))+k[i]+w[i];
   const auto b=(rotate(v[0],2)^rotate(v[0],13)^rotate(v[0],22))+((v[0]&v[1])^(v[0]&v[2])^(v[1]&v[2]));
   v={a+b,v[0],v[1],v[2],v[3]+a,v[4],v[5],v[6]};
  }
  for(std::size_t i=0;i<8;++i)h[i]+=v[i];
 };
 const auto* bytes=reinterpret_cast<const unsigned char*>(data.data());
 const std::size_t whole=data.size()/64*64;
 for(std::size_t at=0;at<whole;at+=64)block(bytes+at);
 std::array<unsigned char,128> tail{};
 const std::size_t rest=data.size()-whole,size=rest<56?64U:128U;
 for(std::size_t i=0;i<rest;++i)tail[i]=bytes[whole+i];
 tail[rest]=0x80;
 const auto bits=static_cast<std::uint64_t>(data.size())*8U;
 for(std::size_t i=0;i<8;++i)tail[size-1-i]=static_cast<unsigned char>(bits>>(8U*i));
 block(tail.data());if(size==128)block(tail.data()+64);
 static constexpr char hex[]="0123456789abcdef";
 std::string out;
 for(const auto word:h)for(int shift=28;shift>=0;shift-=4)out+=hex[(word>>static_cast<unsigned>(shift))&15U];
 return out;
}

// One approval per line: "<sha256> <project folder>".
class Store {
 std::filesystem::path file_;
 std::set<std::pair<std::string,std::string>> approved_;
 static std::string folder_key(const std::filesystem::path& project){
  std::error_code error;
  auto full=std::filesystem::weakly_canonical(project,error);
  if(error)full=std::filesystem::absolute(project,error);
  return path_generic_utf8(full);
 }
public:
 // An empty path keeps approvals for this run only.
 explicit Store(std::filesystem::path file={}):file_(std::move(file)){
  if(file_.empty())return;
  std::ifstream in(file_,std::ios::binary);std::string line;
  while(std::getline(in,line)){
   if(!line.empty()&&line.back()=='\r')line.pop_back();
   if(line.size()>65&&line[64]==' '&&line.find_first_not_of("0123456789abcdef")==64)approved_.insert({line.substr(0,64),line.substr(65)});
  }
 }
 [[nodiscard]] bool approved(const std::filesystem::path& project,const std::string& digest)const{return approved_.count({digest,folder_key(project)})!=0;}
 // False when it could not be written; it then holds for this run only.
 bool approve(const std::filesystem::path& project,const std::vector<std::string>& digests){
  const auto folder=folder_key(project);
  if(folder.find_first_of("\r\n")!=std::string::npos)return false;
  std::string added;
  for(const auto& d:digests)if(d.size()==64&&approved_.insert({d,folder}).second)added+=d+" "+folder+"\n";
  if(added.empty())return true;
  if(file_.empty())return false;
  std::error_code error;std::filesystem::create_directories(file_.parent_path(),error);
  std::ofstream out(file_,std::ios::binary|std::ios::app);
  out<<added;return bool(out.flush());
 }
};

} // namespace mtb::app::native_trust
