#pragma once
#include <filesystem>
#include "utf8_path.hpp"
#include <fstream>
#include <vector>
#include <cstdint>
#include <string>
namespace mtb::stage {
// ZIP32, stored entries, UTF-8 names. No external compressor required.
inline bool write_stage_zip(const std::filesystem::path& directory,std::ostream& out){
 namespace fs=std::filesystem;
 struct Entry{std::string name;uint32_t crc,size,offset;};
 std::vector<Entry> entries;uint64_t pos=0;
 auto put=[&](uint32_t v,unsigned n){for(unsigned i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));pos+=n;};
 auto bytes=[&](const char* p,size_t n){out.write(p,static_cast<std::streamsize>(n));pos+=n;};
 try{
 if(!fs::is_directory(directory))return false;
 for(const auto& f:fs::recursive_directory_iterator(directory)){
 if(f.is_symlink())return false;if(!f.is_regular_file())continue;
 auto name=mtb::path_generic_utf8(f.path().lexically_relative(directory));
 auto size=f.file_size();if(name.empty()||name.size()>65535||size>0xffffffffull||entries.size()>=65535||pos+30+name.size()+size>0xffffffffull)return false;
 std::ifstream in(f.path(),std::ios::binary);if(!in)return false;
 uint32_t crc=0xffffffffu;char buffer[65536];uint64_t count=0;
 while(in.read(buffer,sizeof buffer)||in.gcount()){auto n=in.gcount();count+=n;for(std::streamsize i=0;i<n;++i){crc^=static_cast<unsigned char>(buffer[i]);for(int j=0;j<8;++j)crc=(crc>>1)^(0xedb88320u& (0u-(crc&1u)));}}
 if(in.bad()||count!=size)return false;crc^=0xffffffffu;in.clear();in.seekg(0);
 entries.push_back({name,crc,static_cast<uint32_t>(size),static_cast<uint32_t>(pos)});
 put(0x04034b50,4);put(20,2);put(0x800,2);put(0,2);put(0,2);put(33,2);put(crc,4);put(size,4);put(size,4);put(name.size(),2);put(0,2);bytes(name.data(),name.size());
 count=0;while(in.read(buffer,sizeof buffer)||in.gcount()){auto n=in.gcount();count+=n;if(count>size)return false;bytes(buffer,n);}if(in.bad()||count!=size||!out)return false;
 }
 auto central=pos;
 for(const auto& e:entries){if(pos+46+e.name.size()+22>0xffffffffull)return false;put(0x02014b50,4);put(20,2);put(20,2);put(0x800,2);put(0,2);put(0,2);put(33,2);put(e.crc,4);put(e.size,4);put(e.size,4);put(e.name.size(),2);put(0,2);put(0,2);put(0,2);put(0,2);put(0,4);put(e.offset,4);bytes(e.name.data(),e.name.size());}
 auto length=pos-central;put(0x06054b50,4);put(0,2);put(0,2);put(entries.size(),2);put(entries.size(),2);put(length,4);put(central,4);put(0,2);return bool(out);
 }catch(...){return false;}
}
}
