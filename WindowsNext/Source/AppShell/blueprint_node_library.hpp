#pragma once
// The Blueprint node library shared by Blueprint Studio (Qt editor) and the
// native runtime, so a graph behaves the same in both. Free of Qt and
// <windows.h>; tested by Tests/blueprint_project_runtime_test.cpp.
//
// Type and pin numbers are stored in saved graphs: never renumber them, only
// add new ones.
#include "../Core/blueprint_executor.hpp"
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace mtb::app::blueprint_nodes {
namespace bp = mtb::blueprint;

enum Type : std::uint32_t { OnStart=1, OnTick, Print, Integer, Add, Multiply, Greater, Branch, Sequence, Counter, Last=Counter };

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

// Signed overflow is undefined behaviour in C++, so check before computing.
inline bool add_checked(std::int64_t a,std::int64_t b,std::int64_t& out){
 using L=std::numeric_limits<std::int64_t>;
 if((b>0&&a>L::max()-b)||(b<0&&a<L::min()-b))return false;
 out=a+b;return true;
}
inline bool multiply_checked(std::int64_t a,std::int64_t b,std::int64_t& out){
 using L=std::numeric_limits<std::int64_t>;
 if(a==0||b==0){out=0;return true;}
 if((a==-1&&b==L::min())||(b==-1&&a==L::min()))return false;
 if(a>0?(b>0?a>L::max()/b:b<L::min()/a):(b>0?a<L::min()/b:b<L::max()/a))return false;
 out=a*b;return true;
}

// What the host supplies: where Print goes, an Integer node's value, and a
// Counter node's next count.
struct Bindings {
 std::function<void(bp::GraphId,bp::NodeId,const bp::Value&)> print;
 std::function<std::int64_t(bp::GraphId,bp::NodeId)> integer;
 std::function<std::int64_t(bp::GraphId,bp::NodeId)> count;
};

inline void register_nodes(bp::NodeRegistry& registry,Bindings host){
 using bp::NodeContext;using bp::NodeStatus;
 auto add=[&registry](std::uint32_t type,bp::NodeFunction f){registry.add(type,{info(type)->name,std::move(f)});};
 add(OnStart,[](NodeContext& c){c.fire(1);return NodeStatus::Ok;});
 add(OnTick,[](NodeContext& c){c.fire(1);return NodeStatus::Ok;});
 add(Print,[print=host.print](NodeContext& c){if(print)print(c.graph(),c.node(),c.input(3));c.fire(2);return NodeStatus::Ok;});
 add(Integer,[integer=host.integer](NodeContext& c){c.set_output(1,integer?integer(c.graph(),c.node()):std::int64_t{0});return NodeStatus::Ok;});
 add(Add,[](NodeContext& c){
  std::int64_t r=0;
  if(!add_checked(c.input_as<std::int64_t>(1,0),c.input_as<std::int64_t>(2,0),r)){c.fail("Add: the result is too large");return NodeStatus::Failed;}
  c.set_output(3,r);return NodeStatus::Ok;});
 add(Multiply,[](NodeContext& c){
  std::int64_t r=0;
  if(!multiply_checked(c.input_as<std::int64_t>(1,0),c.input_as<std::int64_t>(2,0),r)){c.fail("Multiply: the result is too large");return NodeStatus::Failed;}
  c.set_output(3,r);return NodeStatus::Ok;});
 add(Greater,[](NodeContext& c){c.set_output(3,c.input_as<std::int64_t>(1,0)>c.input_as<std::int64_t>(2,0));return NodeStatus::Ok;});
 add(Branch,[](NodeContext& c){c.fire(c.input_as<bool>(2,false)?3:4);return NodeStatus::Ok;});
 add(Sequence,[](NodeContext& c){c.fire(2);c.fire(3);return NodeStatus::Ok;});
 add(Counter,[count=host.count](NodeContext& c){c.set_output(3,count?count(c.graph(),c.node()):std::int64_t{0});c.fire(2);return NodeStatus::Ok;});
}

} // namespace mtb::app::blueprint_nodes
