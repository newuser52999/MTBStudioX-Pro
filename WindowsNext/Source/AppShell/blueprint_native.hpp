#pragma once
// What C++ generated from a Blueprint needs to run, and the rules it shares
// with the interpreter. Standard library only: Blueprint Studio writes a copy
// of this file beside the generated code.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::blueprint_native {

// Signed overflow is undefined behaviour in C++, so check before computing.
inline bool add_checked(std::int64_t a,std::int64_t b,std::int64_t& out){
 using L=std::numeric_limits<std::int64_t>;
 if((b>0&&a>(L::max)()-b)||(b<0&&a<(L::min)()-b))return false;
 out=a+b;return true;
}
inline bool subtract_checked(std::int64_t a,std::int64_t b,std::int64_t& out){
 using L=std::numeric_limits<std::int64_t>;
 if((b<0&&a>(L::max)()+b)||(b>0&&a<(L::min)()+b))return false;
 out=a-b;return true;
}
inline bool multiply_checked(std::int64_t a,std::int64_t b,std::int64_t& out){
 using L=std::numeric_limits<std::int64_t>;
 if(a==0||b==0){out=0;return true;}
 if((a==-1&&b==(L::min)())||(b==-1&&a==(L::min)()))return false;
 if(a>0?(b>0?a>(L::max)()/b:b<(L::min)()/a):(b>0?a<(L::min)()/b:b<(L::max)()/a))return false;
 out=a*b;return true;
}

// Functions rather than operators: a graph may compare a value with itself,
// which compilers warn about when written out.
constexpr bool greater(std::int64_t a,std::int64_t b){return a>b;}
constexpr bool equal(std::int64_t a,std::int64_t b){return a==b;}
constexpr bool both(bool a,bool b){return a&&b;}
constexpr bool either(bool a,bool b){return a||b;}

// The running stage, for the Game nodes. Positions are whole stage units.
struct GameState { std::int64_t x=0,y=0,health=0,coins=0,falls=0; bool key=false,grounded=false; };
// The project's timeline, for the Movie nodes.
struct MovieInfo { std::int64_t clips=0,lines=0,length_ms=0; };

inline constexpr const char* no_game="there is no running stage; play the stage to use this node";
inline constexpr const char* no_movie="there is no project timeline here";

// The program the graph runs in. game() and movie() return false when there is none.
class Host {
public:
 virtual ~Host()=default;
 virtual void print(std::string_view text)=0;
 virtual bool game(GameState&){return false;}
 virtual bool movie(MovieInfo&){return false;}
 virtual bool jump(){return false;}
 virtual bool move(std::int64_t){return false;}   // negative left, 0 stand, positive right
};

struct Limits { std::size_t nodes_per_tick=20000,pending=20000; };
struct Error { std::uint64_t node=0; std::string text; };

// Runs the execution flow exactly as the interpreter does: a fired branch runs
// to completion before the next one, and the same limits stop endless loops.
class Graph {
public:
 virtual ~Graph()=default;
 Graph(const Graph&)=delete;
 Graph& operator=(const Graph&)=delete;
 virtual bool start()=0;                          // On Start nodes
 virtual bool tick()=0;                           // On Tick nodes; once per frame
 [[nodiscard]] bool faulted()const{return error_.node!=0;}
 [[nodiscard]] const Error& error()const{return error_;}
protected:
 Graph(Host& host,Limits limits):host_(host),limits_(limits){}
 virtual bool dispatch(std::uint64_t node)=0;
 bool run(std::initializer_list<std::uint64_t> entries){
  if(faulted())return false;
  pending_.assign(std::rbegin(entries),std::rend(entries));
  std::size_t done=0;
  while(!pending_.empty()){
   const auto node=pending_.back();pending_.pop_back();
   if(++done>limits_.nodes_per_tick)return fail(node,"more than "+std::to_string(limits_.nodes_per_tick)+" nodes in one tick (possible endless loop)");
   ++dispatch_;
   if(!dispatch(node)){pending_.clear();return false;}
  }
  return true;
 }
 // Continue with these nodes, the first one first.
 bool fire(std::uint64_t from,std::initializer_list<std::uint64_t> next){
  for(auto it=std::rbegin(next);it!=std::rend(next);++it){
   if(pending_.size()>=limits_.pending)return fail(from,"too many pending nodes");
   pending_.push_back(*it);
  }
  return true;
 }
 bool fail(std::uint64_t node,std::string text){error_={node,std::move(text)};return false;}
 static std::string text(std::int64_t v){return std::to_string(v);}
 static std::string text(bool v){return v?"true":"false";}
 Host& host_;
 std::uint64_t dispatch_=0;                       // pure nodes are evaluated once per dispatch
private:
 Limits limits_;
 std::vector<std::uint64_t> pending_;
 Error error_;
};

// ---- A compiled graph as a library. Only plain C types cross the boundary:
// the program and the library may use different C++ runtimes. Change
// library_version whenever anything below, GameState or MovieInfo changes.
inline constexpr std::uint32_t library_version=1;
struct HostTable {
 void* program;
 void(*print)(void*,const char*,std::size_t)noexcept;
 int(*game)(void*,GameState*)noexcept;
 int(*movie)(void*,MovieInfo*)noexcept;
 int(*jump)(void*)noexcept;
 int(*move)(void*,std::int64_t)noexcept;
};
using VersionFunction=std::uint32_t(*)()noexcept;
using KeyFunction=const char*(*)()noexcept;
using CreateFunction=void*(*)(const HostTable*,std::uint64_t,std::uint64_t)noexcept;
using RunFunction=int(*)(void*)noexcept;
using ErrorFunction=void(*)(void*,std::uint64_t*,char*,std::size_t)noexcept;
using DestroyFunction=void(*)(void*)noexcept;

// Used by the library itself: the program, seen through the table.
class TableHost final : public Host {
 HostTable t_;
public:
 explicit TableHost(const HostTable& t):t_(t){}
 void print(std::string_view s)override{t_.print(t_.program,s.data(),s.size());}
 bool game(GameState& s)override{return t_.game(t_.program,&s)!=0;}
 bool movie(MovieInfo& m)override{return t_.movie(t_.program,&m)!=0;}
 bool jump()override{return t_.jump(t_.program)!=0;}
 bool move(std::int64_t d)override{return t_.move(t_.program,d)!=0;}
};
template<class G> struct Instance {
 TableHost host;G graph;bool broken=false;
 Instance(const HostTable& t,Limits l):host(t),graph(host,l){}
 template<class F> int run(F&& f)noexcept{if(broken)return 0;try{return f()?1:0;}catch(...){broken=true;return 0;}}
};

} // namespace mtb::blueprint_native

#if defined(_WIN32)
#define MTB_BLUEPRINT_EXPORT extern "C" __declspec(dllexport)
#else
#define MTB_BLUEPRINT_EXPORT extern "C" __attribute__((visibility("default")))
#endif
// At the end of every generated file; exports only when building a library.
#ifdef MTB_BLUEPRINT_LIBRARY
#define MTB_BLUEPRINT_LIBRARY_EXPORTS(G,KEY) \
MTB_BLUEPRINT_EXPORT std::uint32_t mtb_blueprint_version()noexcept{return mtb::blueprint_native::library_version;} \
MTB_BLUEPRINT_EXPORT const char* mtb_blueprint_key()noexcept{return KEY;} \
MTB_BLUEPRINT_EXPORT void* mtb_blueprint_create(const mtb::blueprint_native::HostTable* t,std::uint64_t nodes,std::uint64_t pending)noexcept{ \
 try{return new mtb::blueprint_native::Instance<G>(*t,{static_cast<std::size_t>(nodes),static_cast<std::size_t>(pending)});}catch(...){return nullptr;}} \
MTB_BLUEPRINT_EXPORT int mtb_blueprint_start(void* p)noexcept{auto& i=*static_cast<mtb::blueprint_native::Instance<G>*>(p);return i.run([&]{return i.graph.start();});} \
MTB_BLUEPRINT_EXPORT int mtb_blueprint_tick(void* p)noexcept{auto& i=*static_cast<mtb::blueprint_native::Instance<G>*>(p);return i.run([&]{return i.graph.tick();});} \
MTB_BLUEPRINT_EXPORT void mtb_blueprint_error(void* p,std::uint64_t* node,char* text,std::size_t size)noexcept{ \
 auto& i=*static_cast<mtb::blueprint_native::Instance<G>*>(p); \
 const std::string_view e=i.broken?std::string_view("the compiled graph failed"):std::string_view(i.graph.error().text); \
 *node=i.graph.error().node;if(!size)return; \
 const auto n=(std::min)(e.size(),size-1);std::copy_n(e.data(),n,text);text[n]='\0';} \
MTB_BLUEPRINT_EXPORT void mtb_blueprint_destroy(void* p)noexcept{delete static_cast<mtb::blueprint_native::Instance<G>*>(p);}
#else
#define MTB_BLUEPRINT_LIBRARY_EXPORTS(G,KEY)
#endif
