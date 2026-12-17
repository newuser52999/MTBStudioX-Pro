#pragma once
// Loads one compiled Blueprint (a library built from generated C++). The file
// is read and its SHA-256 checked while it is held open against changes, and
// only then loaded, so what was approved is what runs. No code from the file
// runs before that. See native_blueprint_trust.hpp for the approval.
#include "blueprint_native.hpp"
#include "native_blueprint_trust.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <fstream>
#include <iterator>
#endif

namespace mtb::app::native_blueprint {
namespace native = mtb::blueprint_native;

#ifdef _WIN32
inline constexpr const char* library_suffix=".dll";
#else
inline constexpr const char* library_suffix=".so";
#endif
inline constexpr std::size_t max_library_bytes=64U*1024U*1024U;

class Library {
 void* module_=nullptr;
 void* graph_=nullptr;
 native::HostTable table_{};
 native::CreateFunction create_=nullptr;
 native::RunFunction start_=nullptr,tick_=nullptr;
 native::ErrorFunction error_=nullptr;
 native::DestroyFunction destroy_=nullptr;

 template<class F> F find(const char* name)const{
#ifdef _WIN32
  return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(module_),name)));
#else
  return reinterpret_cast<F>(dlsym(module_,name));
#endif
 }
 static native::Host& host(void* p){return *static_cast<native::Host*>(p);}
 // Nothing may be thrown through the library's frames.
 template<class F> static int guarded(F&& f)noexcept{try{return f()?1:0;}catch(...){return 0;}}

 static std::unique_ptr<Library> open(const std::filesystem::path& file,const std::function<bool(const std::string&)>& approved,std::string& why){
  auto out=std::unique_ptr<Library>(new Library);
#ifdef _WIN32
  // Others may read it, not write, rename or delete it, until it is loaded.
  const HANDLE held=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
  if(held==INVALID_HANDLE_VALUE){why="the compiled file could not be opened";return nullptr;}
  const std::unique_ptr<void,int(*)(void*)> close(held,[](void* h){return static_cast<int>(CloseHandle(h));});
  BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};
  if(!GetFileInformationByHandle(held,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))||
     !GetFileSizeEx(held,&size)||size.QuadPart<=0||size.QuadPart>static_cast<LONGLONG>(max_library_bytes)){why="the compiled file is not usable";return nullptr;}
  std::string bytes(static_cast<std::size_t>(size.QuadPart),'\0');DWORD got=0;
  if(!ReadFile(held,bytes.data(),static_cast<DWORD>(bytes.size()),&got,nullptr)||got!=bytes.size()){why="the compiled file could not be read";return nullptr;}
#else
  std::ifstream in(file,std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
  if(bytes.empty()||bytes.size()>max_library_bytes){why="the compiled file is not usable";return nullptr;}
#endif
  if(!approved||!approved(native_trust::sha256(bytes))){why="not approved";return nullptr;}
#ifdef _WIN32
  // Its own imports come from Windows only, never from the project folder.
  const auto full=std::filesystem::absolute(file);
  // Without this, Windows shows its own "Bad Image" window for a damaged file
  // and waits for a click; the caller reports the problem instead.
  DWORD before=0;const BOOL quiet=SetThreadErrorMode(SEM_FAILCRITICALERRORS|SEM_NOOPENFILEERRORBOX,&before);
  out->module_=LoadLibraryExW(full.c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(quiet)SetThreadErrorMode(before,nullptr);
#else
  out->module_=dlopen(std::filesystem::absolute(file).c_str(),RTLD_NOW|RTLD_LOCAL);
#endif
  if(!out->module_){why="the compiled file could not be loaded";return nullptr;}
  return out;
 }
 Library()=default;
public:
 Library(const Library&)=delete;
 Library& operator=(const Library&)=delete;
 ~Library(){
  if(graph_&&destroy_)destroy_(graph_);
  if(!module_)return;
#ifdef _WIN32
  FreeLibrary(static_cast<HMODULE>(module_));
#else
  dlclose(module_);
#endif
 }
 // `approved` gets the file's SHA-256. `key` is the graph it must be built
 // from. Returns nothing, with the reason in `why`, when it cannot be used.
 static std::unique_ptr<Library> load(const std::filesystem::path& file,const std::string& key,
                                      const std::function<bool(const std::string&)>& approved,
                                      native::Host& program,native::Limits limits,std::string& why){
  auto out=open(file,approved,why);
  if(!out)return nullptr;
  const auto version=out->find<native::VersionFunction>("mtb_blueprint_version");
  const auto built=out->find<native::KeyFunction>("mtb_blueprint_key");
  out->create_=out->find<native::CreateFunction>("mtb_blueprint_create");
  out->start_=out->find<native::RunFunction>("mtb_blueprint_start");
  out->tick_=out->find<native::RunFunction>("mtb_blueprint_tick");
  out->error_=out->find<native::ErrorFunction>("mtb_blueprint_error");
  out->destroy_=out->find<native::DestroyFunction>("mtb_blueprint_destroy");
  if(!version||!built||!out->create_||!out->start_||!out->tick_||!out->error_||!out->destroy_){why="the compiled file is not a Blueprint";return nullptr;}
  if(version()!=native::library_version){why="the compiled file is from another version; build it again";return nullptr;}
  if(key!=built()){why="the compiled file is for another graph; build it again";return nullptr;}
  auto& t=out->table_;
  t.program=&program;
  t.print=[](void* p,const char* text,std::size_t size)noexcept{(void)guarded([&]{host(p).print({text,size});return true;});};
  t.game=[](void* p,native::GameState* s)noexcept{return guarded([&]{return host(p).game(*s);});};
  t.movie=[](void* p,native::MovieInfo* m)noexcept{return guarded([&]{return host(p).movie(*m);});};
  t.jump=[](void* p)noexcept{return guarded([&]{return host(p).jump();});};
  t.move=[](void* p,std::int64_t d)noexcept{return guarded([&]{return host(p).move(d);});};
  out->graph_=out->create_(&t,limits.nodes_per_tick,limits.pending);
  if(!out->graph_){why="the compiled graph could not start";return nullptr;}
  return out;
 }
 bool start(){return start_(graph_)!=0;}
 bool tick(){return tick_(graph_)!=0;}
 [[nodiscard]] native::Error error()const{
  native::Error e;char text[256]={};
  error_(graph_,&e.node,text,sizeof text);text[sizeof text-1]='\0';e.text=text;
  return e;
 }
};

} // namespace mtb::app::native_blueprint
