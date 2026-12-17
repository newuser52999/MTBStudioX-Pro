#pragma once
// The Blueprint node library shared by Blueprint Studio (Qt editor) and the
// native runtime, so a graph behaves the same in both. Free of Qt and
// <windows.h>; tested by Tests/blueprint_project_runtime_test.cpp.
//
// Type and pin numbers are stored in saved graphs: never renumber them, only
// add new ones.
#include "blueprint_native.hpp"
#include "../Core/blueprint_executor.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace mtb::app::blueprint_nodes {
namespace bp = mtb::blueprint;

enum Type : std::uint32_t { OnStart=1, OnTick, Print, Integer, Add, Multiply, Greater, Branch, Sequence, Counter,
 Subtract, Equal, Not, And, Or, DoOnce,
 // Game: the running stage (stage::StagePlay). Movie: the project's timeline.
 PlayerPosition=100, PlayerStatus, PlayerJump, PlayerMove,
 TimelineInfo=200 };

struct PinInfo { bp::PinId id; bp::PinDirection dir; bp::PinType type; const char* label; bool required; };
struct NodeInfo { std::uint32_t type; const char* name; const char* category; std::vector<PinInfo> pins; };

inline const std::vector<NodeInfo>& library(){
 using D=bp::PinDirection; using T=bp::PinType;
 static const std::vector<NodeInfo> list={
  {OnStart,"On Start","Events",{{1,D::Output,T::Execution,"",false}}},
  {OnTick,"On Tick","Events",{{1,D::Output,T::Execution,"",false}}},
  {Print,"Print","Output",{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"",false},{3,D::Input,T::Any,"value",false}}},
  {Integer,"Integer","Values",{{1,D::Output,T::Integer,"value",false}}},
  {Add,"Add","Math",{{1,D::Input,T::Integer,"a",true},{2,D::Input,T::Integer,"b",true},{3,D::Output,T::Integer,"sum",false}}},
  {Multiply,"Multiply","Math",{{1,D::Input,T::Integer,"a",true},{2,D::Input,T::Integer,"b",true},{3,D::Output,T::Integer,"product",false}}},
  {Greater,"Greater Than","Math",{{1,D::Input,T::Integer,"a",true},{2,D::Input,T::Integer,"b",true},{3,D::Output,T::Boolean,"a > b",false}}},
  {Branch,"Branch","Flow",{{1,D::Input,T::Execution,"",false},{2,D::Input,T::Boolean,"condition",false},{3,D::Output,T::Execution,"true",false},{4,D::Output,T::Execution,"false",false}}},
  {Sequence,"Sequence","Flow",{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"first",false},{3,D::Output,T::Execution,"then",false}}},
  {Counter,"Counter","Values",{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"",false},{3,D::Output,T::Integer,"count",false}}},
  {DoOnce,"Do Once","Flow",{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"",false}}},
  {Subtract,"Subtract","Math",{{1,D::Input,T::Integer,"a",true},{2,D::Input,T::Integer,"b",true},{3,D::Output,T::Integer,"a - b",false}}},
  {Equal,"Equal","Math",{{1,D::Input,T::Integer,"a",true},{2,D::Input,T::Integer,"b",true},{3,D::Output,T::Boolean,"a = b",false}}},
  {Not,"Not","Logic",{{1,D::Input,T::Boolean,"a",true},{2,D::Output,T::Boolean,"not a",false}}},
  {And,"And","Logic",{{1,D::Input,T::Boolean,"a",true},{2,D::Input,T::Boolean,"b",true},{3,D::Output,T::Boolean,"both",false}}},
  {Or,"Or","Logic",{{1,D::Input,T::Boolean,"a",true},{2,D::Input,T::Boolean,"b",true},{3,D::Output,T::Boolean,"either",false}}},
  {PlayerPosition,"Player Position","Game",{{1,D::Output,T::Integer,"x",false},{2,D::Output,T::Integer,"y",false}}},
  {PlayerStatus,"Player Status","Game",{{1,D::Output,T::Integer,"health",false},{2,D::Output,T::Integer,"coins",false},{3,D::Output,T::Integer,"falls",false},{4,D::Output,T::Boolean,"has key",false},{5,D::Output,T::Boolean,"on ground",false}}},
  {PlayerJump,"Player Jump","Game",{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"",false}}},
  {PlayerMove,"Player Move","Game",{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"",false},{3,D::Input,T::Integer,"direction",true}}},
  {TimelineInfo,"Timeline Info","Movie",{{1,D::Output,T::Integer,"clips",false},{2,D::Output,T::Integer,"dialogue lines",false},{3,D::Output,T::Integer,"length ms",false}}},
 };
 return list;
}
inline const NodeInfo* info(std::uint32_t type){
 for(const auto& n:library())if(n.type==type)return &n;
 return nullptr;
}
// Whether a saved node still has exactly the pins this library gives its
// type. A graph file is untrusted input: without this check a hand-made file
// could, for example, give Add an Execution pin.
inline bool matches_library(const bp::GraphNode& node){
 const auto* i=info(node.type_id);
 if(!i||i->pins.size()!=node.pins.size())return false;
 for(const auto& want:i->pins){
  const auto* have=bp::detail::find_pin(node,want.id);
  if(!have||have->direction!=want.dir||have->type!=want.type||have->required!=want.required)return false;
 }
 return true;
}

inline std::string value_text(const bp::Value& v){
 if(std::holds_alternative<std::monostate>(v))return "(none)";
 if(const auto* b=std::get_if<bool>(&v))return *b?"true":"false";
 if(const auto* i=std::get_if<std::int64_t>(&v))return std::to_string(*i);
 if(const auto* d=std::get_if<double>(&v))return std::to_string(*d);
 if(const auto* s=std::get_if<std::string>(&v))return *s;
 if(const auto* p=std::get_if<bp::Vec3>(&v))return "("+std::to_string(p->x)+", "+std::to_string(p->y)+", "+std::to_string(p->z)+")";
 return {};
}

// Shared with generated C++ (blueprint_native.hpp).
using blueprint_native::add_checked;using blueprint_native::subtract_checked;using blueprint_native::multiply_checked;

// What the host supplies: where Print goes, an Integer node's value, and how
// often a Counter or Do Once node has run (1 the first time).
struct Bindings {
 std::function<void(bp::GraphId,bp::NodeId,const bp::Value&)> print;
 std::function<std::int64_t(bp::GraphId,bp::NodeId)> integer;
 std::function<std::int64_t(bp::GraphId,bp::NodeId)> count;
 // Optional; a missing one (or one returning false) makes its nodes fail.
 std::function<bool(blueprint_native::GameState&)> game;
 std::function<bool(blueprint_native::MovieInfo&)> movie;
 std::function<bool()> jump;
 std::function<bool(std::int64_t)> move;
};

inline void register_nodes(bp::NodeRegistry& registry,Bindings host){
 using bp::NodeContext;using bp::NodeStatus;using Int=std::int64_t;
 auto add=[&registry](std::uint32_t type,bp::NodeFunction f){registry.add(type,{info(type)->name,std::move(f)});};
 // Inputs are read into locals first: the order inputs are evaluated in must
 // not depend on the compiler, or the first error could differ.
 auto math=[&add](std::uint32_t type,bool(*f)(Int,Int,Int&),const char* too_large){
  add(type,[f,too_large](NodeContext& c){
   const Int a=c.input_as<Int>(1,0);const Int b=c.input_as<Int>(2,0);Int r=0;
   if(!f(a,b,r)){c.fail(too_large);return NodeStatus::Failed;}
   c.set_output(3,r);return NodeStatus::Ok;});};
 auto compare=[&add](std::uint32_t type,bool(*f)(Int,Int)){
  add(type,[f](NodeContext& c){const Int a=c.input_as<Int>(1,0);const Int b=c.input_as<Int>(2,0);c.set_output(3,f(a,b));return NodeStatus::Ok;});};
 auto logic=[&add](std::uint32_t type,bool(*f)(bool,bool)){
  add(type,[f](NodeContext& c){const bool a=c.input_as<bool>(1,false);const bool b=c.input_as<bool>(2,false);c.set_output(3,f(a,b));return NodeStatus::Ok;});};

 add(OnStart,[](NodeContext& c){c.fire(1);return NodeStatus::Ok;});
 add(OnTick,[](NodeContext& c){c.fire(1);return NodeStatus::Ok;});
 add(Print,[print=host.print](NodeContext& c){const auto v=c.input(3);if(print)print(c.graph(),c.node(),v);c.fire(2);return NodeStatus::Ok;});
 add(Integer,[integer=host.integer](NodeContext& c){c.set_output(1,integer?integer(c.graph(),c.node()):Int{0});return NodeStatus::Ok;});
 math(Add,add_checked,"Add: the result is too large");
 math(Subtract,subtract_checked,"Subtract: the result is too large");
 math(Multiply,multiply_checked,"Multiply: the result is too large");
 compare(Greater,blueprint_native::greater);
 compare(Equal,blueprint_native::equal);
 logic(And,blueprint_native::both);
 logic(Or,blueprint_native::either);
 add(Not,[](NodeContext& c){c.set_output(2,!c.input_as<bool>(1,false));return NodeStatus::Ok;});
 add(Branch,[](NodeContext& c){c.fire(c.input_as<bool>(2,false)?3:4);return NodeStatus::Ok;});
 add(Sequence,[](NodeContext& c){c.fire(2);c.fire(3);return NodeStatus::Ok;});
 add(Counter,[count=host.count](NodeContext& c){c.set_output(3,count?count(c.graph(),c.node()):Int{0});c.fire(2);return NodeStatus::Ok;});
 add(DoOnce,[count=host.count](NodeContext& c){if(count&&count(c.graph(),c.node())==1)c.fire(2);return NodeStatus::Ok;});

 // Game and Movie nodes read the real stage and timeline. Without one they
 // fail and say so, rather than returning made-up zeros.
 add(PlayerPosition,[game=host.game](NodeContext& c){
  blueprint_native::GameState s;if(!game||!game(s)){c.fail(blueprint_native::no_game);return NodeStatus::Failed;}
  c.set_output(1,s.x);c.set_output(2,s.y);return NodeStatus::Ok;});
 add(PlayerStatus,[game=host.game](NodeContext& c){
  blueprint_native::GameState s;if(!game||!game(s)){c.fail(blueprint_native::no_game);return NodeStatus::Failed;}
  c.set_output(1,s.health);c.set_output(2,s.coins);c.set_output(3,s.falls);c.set_output(4,s.key);c.set_output(5,s.grounded);return NodeStatus::Ok;});
 add(PlayerJump,[jump=host.jump](NodeContext& c){
  if(!jump||!jump()){c.fail(blueprint_native::no_game);return NodeStatus::Failed;}
  c.fire(2);return NodeStatus::Ok;});
 add(PlayerMove,[move=host.move](NodeContext& c){
  const Int direction=c.input_as<Int>(3,0);
  if(!move||!move(direction)){c.fail(blueprint_native::no_game);return NodeStatus::Failed;}
  c.fire(2);return NodeStatus::Ok;});
 add(TimelineInfo,[movie=host.movie](NodeContext& c){
  blueprint_native::MovieInfo m;if(!movie||!movie(m)){c.fail(blueprint_native::no_movie);return NodeStatus::Failed;}
  c.set_output(1,m.clips);c.set_output(2,m.lines);c.set_output(3,m.length_ms);return NodeStatus::Ok;});
}

} // namespace mtb::app::blueprint_nodes
