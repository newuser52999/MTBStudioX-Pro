// Generated C++ against the interpreter: the same graphs, the same changing
// game, the same limits. Every print, command, value read and error must match
// in order, frame by frame.
#include "native_blueprint_graphs.hpp"
#include "native_blueprint_generated.inc"
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

namespace native=mtb::blueprint_native;
namespace cpp=mtb::app::blueprint_cpp;

struct World final : native::Host {
 std::vector<std::string> log;std::int64_t frame=0;bool present=true;
 void print(std::string_view t)override{log.push_back("print "+std::string(t));}
 bool game(native::GameState& s)override{
  log.push_back("read game");
  if(!present)return false;
  s={frame*37-100,272-frame%9,100-frame,frame/3,frame/10,frame%4==0,frame%3!=0};return true;}
 bool movie(native::MovieInfo& m)override{log.push_back("read movie");if(!present)return false;m={3,2,12500};return true;}
 bool jump()override{log.push_back("jump");return present;}
 bool move(std::int64_t d)override{log.push_back("move "+std::to_string(d));return present;}
};

static int failures=0;
static void fail(const std::string& name,const char* what,int frame){if(++failures<20)std::printf("FAILED %s, frame %d: %s\n",name.c_str(),frame,what);}

int main(){
 const auto cases=parity::cases();
 if(cases.size()!=std::size(native::generated::all)){std::printf("FAILED: %zu graphs but %zu generated\n",cases.size(),std::size(native::generated::all));return 1;}
 std::size_t prints=0,faults=0,frames=0,commands=0;
 for(std::size_t i=0;i<cases.size();++i)for(const bool present:{true,false}){
  const auto& c=cases[i];
  World a,b;a.present=b.present=present;
  parity::NodeRegistry registry;std::map<std::uint64_t,std::int64_t> counts;
  parity::nodes::register_nodes(registry,{
   [&](auto,auto,const auto& v){a.print(parity::nodes::value_text(v));},
   [&](auto,auto n){return c.values.at(n);},[&](auto,auto n){return ++counts[n];},
   [&](auto& s){return a.game(s);},[&](auto& m){return a.movie(m);},[&]{return a.jump();},[&](std::int64_t d){return a.move(d);}});
  parity::BlueprintExecutionHooks hooks(16U);
  parity::ExecutionLimits limits;limits.max_nodes_per_tick=300;limits.max_pending=64;
  parity::GraphExecutor interpreter(registry,hooks,limits);
  if(!interpreter.load(c.graph).ok()){fail(c.name,"the interpreter refused it",0);continue;}
  auto compiled=native::generated::all[i](b,{300,64});
  bool stopped=false;
  for(int frame=0;frame<=40&&!stopped;++frame){
   a.frame=b.frame=frame;
   bool any=false;
   for(const auto& n:c.graph.nodes)if(n.type_id==(frame?parity::nodes::OnTick:parity::nodes::OnStart)){any=true;interpreter.trigger(1,n.id);}
   const bool bad=any&&interpreter.tick(1)==parity::TickResult::Faulted;
   const bool ok=frame?compiled->tick():compiled->start();
   ++frames;
   if(ok==bad)fail(c.name,"only one of them stopped",frame);
   if(bad){
    const auto e=interpreter.error(1);stopped=true;++faults;
    if(e.node!=compiled->error().node||e.message!=compiled->error().text){
     fail(c.name,"the errors differ",frame);
     std::printf("  %llu %s\n  %llu %s\n",static_cast<unsigned long long>(e.node),e.message.c_str(),static_cast<unsigned long long>(compiled->error().node),compiled->error().text.c_str());}
   }
   if(a.log!=b.log){fail(c.name,"the output differs",frame);break;}
  }
  for(const auto& l:a.log){prints+=l.rfind("print",0)==0;commands+=l.rfind("jump",0)==0||l.rfind("move",0)==0;}
 }
 // The comparison must have had something to compare.
 if(prints<1000||faults<20||commands<200){std::printf("FAILED: too little was exercised\n");++failures;}

 // What cannot be reproduced exactly is refused, with the node named.
 auto refused=[](const parity::Case& c,parity::NodeId node,const char* why){
  const auto r=cpp::generate(c.graph,c.values,c.name);
  if(r.ok()||!r.source.empty()||r.node!=node||r.problem.find(why)==std::string::npos){std::printf("FAILED: %s gave '%s' at node %llu\n",c.name.c_str(),r.problem.c_str(),static_cast<unsigned long long>(r.node));++failures;}
 };
 using parity::Builder;namespace nodes=parity::nodes;
 {Builder b("value loop");const auto x=b.add(nodes::Not),y=b.add(nodes::Not);b.wire(x,2,y,1).wire(y,2,x,1);refused(b.c,1,"depends on itself");}
 {Builder b("long chain");auto last=b.add(nodes::PlayerStatus);parity::PinId pin=4;for(int i=0;i<300;++i){const auto n=b.add(nodes::Not);b.wire(last,pin,n,1);last=n;pin=2;}refused(b.c,257,"too long");}
 {Builder b("open input");b.add(nodes::Not);refused(b.c,1,"required input");}
 {Builder b("unknown");b.add(nodes::Print);b.c.graph.nodes[0].type_id=999;refused(b.c,1,"unknown node type");}
 {Builder b("wrong pins");b.add(nodes::Print);b.c.graph.nodes[0].pins.pop_back();refused(b.c,1,"do not match");}
 {Builder b("execution into a value");const auto s=b.add(nodes::OnStart),p=b.add(nodes::Print);b.wire(s,1,p,3);refused(b.c,2,"execution wire");}
 // Names can hold anything a file name can; the code must not.
 if(cpp::identifier("a b")==cpp::identifier("a_b")||cpp::identifier("x\n#include\\")!="Graphx_0a_23include_5c"){std::printf("FAILED: identifiers\n");++failures;}

 std::printf("%zu graphs, %zu frames, %zu prints, %zu player commands, %zu stopped with the same error\n",cases.size()*2,frames,prints,commands,faults);
 if(failures){std::printf("%d failure(s)\n",failures);return 1;}
 std::printf("native_blueprint_parity_test: all checks passed\n");
 return 0;
}
