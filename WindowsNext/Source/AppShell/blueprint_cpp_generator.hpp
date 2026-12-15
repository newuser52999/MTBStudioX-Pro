#pragma once
// Turns a Blueprint into C++ that behaves exactly like the interpreter
// (Core GraphExecutor with blueprint_node_library.hpp). Anything it cannot
// reproduce exactly is refused with a reason; it never changes behaviour
// silently. Generating is only text: nothing is compiled or run here.
// Tests/native_blueprint_parity_test.cpp compares both on the same graphs.
#include "blueprint_node_library.hpp"
#include "blueprint_project_runtime.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::app::blueprint_cpp {
namespace bp = mtb::blueprint;
namespace nodes = mtb::app::blueprint_nodes;

struct Result {
 std::string source;       // empty when refused
 std::string class_name;
 bp::NodeId node=0;        // where the problem is, if it is at one node
 std::string problem;
 [[nodiscard]] bool ok()const{return problem.empty();}
};

// A C++ identifier from any graph name; different names give different ones.
inline std::string identifier(std::string_view name){
 static constexpr char hex[]="0123456789abcdef";
 std::string out=name.empty()?"Graph_":"Graph";   // no "__", which C++ reserves
 for(const char ch:name){
  const auto c=static_cast<unsigned char>(ch);
  if((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z'))out+=ch;
  else{out+='_';out+=hex[c>>4U];out+=hex[c&15U];}
 }
 return out;
}

namespace cpp_detail {
class Writer {
 using Key=std::pair<bp::NodeId,bp::PinId>;
 const bp::GraphDocument& g_;
 const blueprint_runtime::NodeValues& values_;
 std::map<bp::NodeId,const bp::GraphNode*> by_id_;
 std::map<Key,bp::GraphEndpoint> source_;
 std::map<Key,std::vector<bp::NodeId>> next_;
 std::set<bp::NodeId> used_;                 // pure nodes something reads
 std::string members_,functions_,cases_;
 Result result_;

 static std::string n(std::uint64_t v){return std::to_string(v);}
 static std::string literal(std::int64_t v){
  return v==(std::numeric_limits<std::int64_t>::min)()?"(-9223372036854775807LL-1)":std::to_string(v)+"LL";
 }
 static std::string var(bp::NodeId id,bp::PinId pin){return "v"+n(id)+"_"+n(pin)+"_";}
 bool refuse(bp::NodeId node,std::string why){result_.node=node;result_.problem=std::move(why);return false;}
 [[nodiscard]] bool pure(bp::NodeId id)const{
  for(const auto& p:by_id_.at(id)->pins)if(p.type==bp::PinType::Execution)return false;
  return true;
 }
 [[nodiscard]] const bp::GraphEndpoint* from(bp::NodeId id,bp::PinId pin)const{
  const auto it=source_.find({id,pin});return it==source_.end()?nullptr:&it->second;
 }
 // Evaluates the node behind an input; nothing for stored or missing values.
 [[nodiscard]] std::string prepare(bp::NodeId id,bp::PinId pin)const{
  const auto* s=from(id,pin);
  return s&&pure(s->node_id)?"  if(!eval"+n(s->node_id)+"())return false;\n":std::string();
 }
 [[nodiscard]] std::string value(bp::NodeId id,bp::PinId pin,const char* fallback)const{
  const auto* s=from(id,pin);return s?var(s->node_id,s->pin_id):fallback;
 }
 [[nodiscard]] std::string list(bp::NodeId id,bp::PinId pin)const{
  std::string out;
  if(const auto it=next_.find({id,pin});it!=next_.end())for(const auto t:it->second)out+=(out.empty()?"":",")+n(t);
  return out;
 }
 [[nodiscard]] std::string fire(bp::NodeId id,const std::string& targets)const{return "   return fire("+n(id)+",{"+targets+"});\n";}

 bool index(){
  if(!bp::validate_graph(g_).valid())return refuse(0,"the graph is not valid");
  for(const auto& node:g_.nodes){
   if(!nodes::info(node.type_id))return refuse(node.id,"unknown node type "+std::to_string(node.type_id));
   if(!nodes::matches_library(node))return refuse(node.id,"the node's pins do not match its type");
   by_id_.emplace(node.id,&node);
  }
  for(const auto& c:g_.connections){
   const auto a=bp::detail::find_pin(*by_id_.at(c.from.node_id),c.from.pin_id)->type;
   const auto b=bp::detail::find_pin(*by_id_.at(c.to.node_id),c.to.pin_id)->type;
   if((a==bp::PinType::Execution)!=(b==bp::PinType::Execution))return refuse(c.to.node_id,"an execution wire is joined to a value pin");
   if(a==bp::PinType::Execution)next_[{c.from.node_id,c.from.pin_id}].push_back(c.to.node_id);
   else if(!source_.emplace(Key{c.to.node_id,c.to.pin_id},c.from).second)return refuse(c.to.node_id,"a data input has more than one wire");
  }
  for(const auto& node:g_.nodes)for(const auto& p:node.pins)
   if(p.required&&p.direction==bp::PinDirection::Input&&p.type!=bp::PinType::Execution&&!from(node.id,p.id))
    return refuse(node.id,"a required input is not connected");
  return true;
 }
 // Every chain of pure nodes must end, and stay within the interpreter's depth limit.
 bool check_depth(){
  std::map<bp::NodeId,std::size_t> depth;      // longest chain below, 0 while being visited
  struct Visit{bp::NodeId id;std::vector<bp::NodeId> inputs;std::size_t at=0,deepest=0;};
  auto inputs=[&](bp::NodeId id){
   std::vector<bp::NodeId> out;
   for(const auto& p:by_id_.at(id)->pins)if(const auto* s=from(id,p.id);s&&pure(s->node_id))out.push_back(s->node_id);
   return out;
  };
  for(const auto& node:g_.nodes){
   if(depth.count(node.id)||!pure(node.id))continue;
   std::vector<Visit> stack;stack.push_back({node.id,inputs(node.id)});depth[node.id]=0;
   while(!stack.empty()){
    auto& v=stack.back();
    if(v.at<v.inputs.size()){
     const auto next=v.inputs[v.at];const auto it=depth.find(next);
     if(it==depth.end()){depth[next]=0;stack.push_back({next,inputs(next)});continue;}
     if(it->second==0)return refuse(next,"the node's value depends on itself");
     v.deepest=(std::max)(v.deepest,it->second);++v.at;continue;
    }
    const auto total=v.deepest+1;
    if(total>bp::ExecutionLimits{}.max_pure_depth)return refuse(v.id,"the chain of values is too long");
    depth[v.id]=total;stack.pop_back();
   }
  }
  // Only values that an executed node can read are generated.
  std::vector<bp::NodeId> open;
  for(const auto& node:g_.nodes)if(!pure(node.id))for(const auto id:inputs(node.id))open.push_back(id);
  while(!open.empty()){const auto id=open.back();open.pop_back();if(used_.insert(id).second)for(const auto i:inputs(id))open.push_back(i);}
  return true;
 }

 void member(const char* type,bp::NodeId id,bp::PinId pin,const char* initial){members_+=std::string(" ")+type+" "+var(id,pin)+"="+initial+";\n";}
 void pure_node(const bp::GraphNode& node){
  const auto id=node.id;const auto type=node.type_id;const auto i=n(id);
  for(const auto& p:node.pins)if(p.direction==bp::PinDirection::Output)
   member(p.type==bp::PinType::Boolean?"bool":"std::int64_t",id,p.id,p.type==bp::PinType::Boolean?"false":"0");
  if(type==nodes::Integer){
   const auto v=values_.find(id);
   functions_+=" bool eval"+i+"(){"+var(id,1)+"="+literal(v==values_.end()?0:v->second)+";return true;}   // Integer\n";
   return;
  }
  members_+=" std::uint64_t at"+i+"_=0;\n";
  std::string body;
  auto checked=[&](const char* f,const char* why){
   body=prepare(id,1)+prepare(id,2)+"  if(!"+f+"("+value(id,1,"0LL")+","+value(id,2,"0LL")+","+var(id,3)+"))return fail("+i+",\""+why+"\");\n";};
  auto binary=[&](const char* f,const char* fallback){
   body=prepare(id,1)+prepare(id,2)+"  "+var(id,3)+"="+f+"("+value(id,1,fallback)+","+value(id,2,fallback)+");\n";};
  switch(type){
   case nodes::Add:checked("add_checked","Add: the result is too large");break;
   case nodes::Subtract:checked("subtract_checked","Subtract: the result is too large");break;
   case nodes::Multiply:checked("multiply_checked","Multiply: the result is too large");break;
   case nodes::Greater:binary("greater","0LL");break;
   case nodes::Equal:binary("equal","0LL");break;
   case nodes::And:binary("both","false");break;
   case nodes::Or:binary("either","false");break;
   case nodes::Not:body=prepare(id,1)+"  "+var(id,2)+"=!"+value(id,1,"false")+";\n";break;
   case nodes::PlayerPosition:
    body="  GameState s;if(!host_.game(s))return fail("+i+",no_game);\n  "+var(id,1)+"=s.x;"+var(id,2)+"=s.y;\n";break;
   case nodes::PlayerStatus:
    body="  GameState s;if(!host_.game(s))return fail("+i+",no_game);\n  "+var(id,1)+"=s.health;"+var(id,2)+"=s.coins;"+var(id,3)+"=s.falls;"+var(id,4)+"=s.key;"+var(id,5)+"=s.grounded;\n";break;
   case nodes::TimelineInfo:
    body="  MovieInfo m;if(!host_.movie(m))return fail("+i+",no_movie);\n  "+var(id,1)+"=m.clips;"+var(id,2)+"=m.lines;"+var(id,3)+"=m.length_ms;\n";break;
   default:(void)refuse(id,std::string(nodes::info(type)->name)+" has no C++ form yet");return;
  }
  functions_+=" bool eval"+i+"(){   // "+nodes::info(type)->name+"\n  if(at"+i+"_==dispatch_)return true;\n"+body+"  at"+i+"_=dispatch_;return true;\n }\n";
 }
 void executed_node(const bp::GraphNode& node){
  const auto id=node.id;const auto i=n(id);
  std::string body;
  auto input=[&](bp::PinId pin){auto p=prepare(id,pin);return p.empty()?p:" "+p;};
  switch(node.type_id){
   case nodes::OnStart:case nodes::OnTick:body=fire(id,list(id,1));break;
   case nodes::Print:{
    const auto* s=from(id,3);
    std::string shown="\"(none)\"";
    if(s)shown=pure(s->node_id)?"text("+var(s->node_id,s->pin_id)+")":"ran"+n(s->node_id)+"_?text("+var(s->node_id,s->pin_id)+"):std::string(\"(none)\")";
    body=input(3)+"   host_.print("+shown+");\n"+fire(id,list(id,2));break;}
   case nodes::Branch:
    body=input(2)+"   if("+value(id,2,"false")+")return fire("+i+",{"+list(id,3)+"});\n"+fire(id,list(id,4));break;
   case nodes::Sequence:{
    auto all=list(id,2);const auto then=list(id,3);if(!all.empty()&&!then.empty())all+=",";
    body=fire(id,all+then);break;}
   case nodes::Counter:
    member("std::int64_t",id,3,"0");members_+=" bool ran"+i+"_=false;\n";
    body="   ++"+var(id,3)+";ran"+i+"_=true;\n"+fire(id,list(id,2));break;
   case nodes::DoOnce:
    members_+=" bool done"+i+"_=false;\n";
    body="   if(done"+i+"_)return true;\n   done"+i+"_=true;\n"+fire(id,list(id,2));break;
   case nodes::PlayerJump:body="   if(!host_.jump())return fail("+i+",no_game);\n"+fire(id,list(id,2));break;
   case nodes::PlayerMove:body=input(3)+"   if(!host_.move("+value(id,3,"0LL")+"))return fail("+i+",no_game);\n"+fire(id,list(id,2));break;
   default:(void)refuse(id,std::string(nodes::info(node.type_id)->name)+" has no C++ form yet");return;
  }
  cases_+="  case "+i+":   // "+nodes::info(node.type_id)->name+"\n"+body;
 }

public:
 Writer(const bp::GraphDocument& g,const blueprint_runtime::NodeValues& values):g_(g),values_(values){}
 Result write(std::string_view name){
  result_.class_name=identifier(name);
  if(!index()||!check_depth())return std::move(result_);
  std::string starts,ticks;
  for(const auto& node:g_.nodes){
   if(node.type_id==nodes::OnStart)starts+=(starts.empty()?"":",")+n(node.id);
   if(node.type_id==nodes::OnTick)ticks+=(ticks.empty()?"":",")+n(node.id);
   if(!pure(node.id))executed_node(node);
   else if(used_.count(node.id))pure_node(node);
   if(!result_.ok())return std::move(result_);
  }
  const auto& c=result_.class_name;
  result_.source=
   "// Generated by MTBStudioX Pro Blueprint Studio. Changes here are lost when it\n"
   "// is generated again.\n"
   "#include \"blueprint_native.hpp\"\n#include <memory>\n\n"
   "namespace mtb::blueprint_native::generated {\nnamespace {\n"
   "class "+c+" final : public Graph {\npublic:\n"
   " "+c+"(Host& host,Limits limits):Graph(host,limits){}\n"
   " bool start()override{return run({"+starts+"});}\n"
   " bool tick()override{return run({"+ticks+"});}\n"
   "private:\n"+members_+functions_+
   " bool dispatch(std::uint64_t node)override{\n  switch(node){\n"+cases_+"  default:return fail(node,\"unknown node\");\n  }\n }\n};\n}\n"
   "std::unique_ptr<Graph> make_"+c+"(Host& host,Limits limits){return std::make_unique<"+c+">(host,limits);}\n}\n";
  return std::move(result_);
 }
};
} // namespace cpp_detail

inline Result generate(const bp::GraphDocument& graph,const blueprint_runtime::NodeValues& values,std::string_view name){
 return cpp_detail::Writer(graph,values).write(name);
}

} // namespace mtb::app::blueprint_cpp
