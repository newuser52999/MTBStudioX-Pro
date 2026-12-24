#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>
#include <string>

namespace mtb::shell::utf8_config {

// Room for 64 stage paths of 32,767 UTF-16 units at up to 3 bytes per
// unit, plus quoting and numeric fields. Bound allocations before decoding.
inline constexpr int max_bytes=8*1024*1024;

template<class Config, class Parser>
bool load(const std::filesystem::path& file,Config& config,Parser parse){
 std::ifstream input(file,std::ios::binary|std::ios::ate);
 const std::streamoff length=input.tellg();
 if(length<=0||length>max_bytes)return false;
 std::string bytes(static_cast<std::size_t>(length),'\0');
 if(!input.seekg(0)||!input.read(bytes.data(),length)||bytes.find('\0')!=std::string::npos)return false;
 const auto size=static_cast<int>(length);
 const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),size,nullptr,0);
 if(count<=0)return false;
 std::wstring text(static_cast<std::size_t>(count),L'\0');
 if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),size,text.data(),count)!=count)return false;
 std::wistringstream in(text);
 in.imbue(std::locale::classic());
 if(text.front()==L'\uFEFF')in.get();
 return parse(in,config);
}

template<class Config, class Serializer>
bool save(const std::filesystem::path& file,const Config& config,Serializer serialize){
 std::wostringstream out;
 out.imbue(std::locale::classic());
 if(!serialize(out,config)||!out)return false;
 const auto text=out.str();
 if(text.empty()||text.size()>max_bytes||text.find(L'\0')!=std::wstring::npos)return false;
 const auto size=static_cast<int>(text.size());
 const int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),size,nullptr,0,nullptr,nullptr);
 if(count<=0||count>max_bytes)return false;
 std::string bytes(static_cast<std::size_t>(count),'\0');
 if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),size,bytes.data(),count,nullptr,nullptr)!=count)return false;
 // Convert before opening the destination. Windows text mode retains CRLF.
 std::ofstream output(file);
 if(!output.write(bytes.data(),count))return false;
 output.close();
 return bool(output);
}
} // namespace mtb::shell::utf8_config
