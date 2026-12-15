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

} // namespace mtb::blueprint_native
