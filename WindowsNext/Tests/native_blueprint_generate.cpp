// Build step of native_blueprint_parity_test: writes the C++ for every graph
// in native_blueprint_graphs.hpp, and a table of the results. With a second
// argument, also the sample graph and its C++ for native_blueprint_library_test.
#include "native_blueprint_graphs.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>

// On Start -> Print(length); On Tick -> Counter -> Print(count * 3 + x) -> Player Move(x - 40) -> Do Once -> Player Jump
static int write_sample(const std::filesystem::path& folder){
 namespace nodes=parity::nodes;
 parity::Builder b("sample");
 const auto s=b.add(nodes::OnStart),t=b.add(nodes::OnTick),three=b.add(nodes::Integer,3),forty=b.add(nodes::Integer,40);
 const auto count=b.add(nodes::Counter),pos=b.add(nodes::PlayerPosition),line=b.add(nodes::TimelineInfo);
 const auto product=b.binary(nodes::Multiply,count,3,three,1),sum=b.binary(nodes::Add,product,3,pos,1),side=b.binary(nodes::Subtract,pos,1,forty,1);
 const auto length=b.print(line,3),shown=b.print(sum,3),move=b.add(nodes::PlayerMove),once=b.add(nodes::DoOnce),jump=b.add(nodes::PlayerJump);
 b.wire(side,3,move,3).wire(s,1,length,1).wire(t,1,count,1).wire(count,2,shown,1).wire(shown,2,move,1).wire(move,2,once,1).wire(once,2,jump,1);
 const auto r=mtb::app::blueprint_cpp::generate(b.c.graph,b.c.values,b.c.name);
 if(!r.ok())return 1;
 std::filesystem::create_directories(folder);
 std::ofstream graph(folder/"sample.mtbbp",std::ios::binary),values(folder/"sample.mtbbp.values",std::ios::binary),code(folder/"sample.cpp",std::ios::binary);
 code<<r.source;
 return parity::save_graph_document(graph,b.c.graph)&&mtb::app::blueprint_runtime::save_values(values,b.c.values)&&code.flush()?0:1;
}

int main(int argc,char** argv){
 if(argc!=2&&argc!=3)return 2;
 if(argc==3&&write_sample(argv[2]))return 1;
 std::ofstream out(argv[1],std::ios::binary);
 std::string table;
 for(const auto& c:parity::cases()){
  const auto r=mtb::app::blueprint_cpp::generate(c.graph,c.values,c.name);
  if(!r.ok()){std::fprintf(stderr,"%s: node %llu: %s\n",c.name.c_str(),static_cast<unsigned long long>(r.node),r.problem.c_str());return 1;}
  out<<r.source;table+=" make_"+r.class_name+",\n";
 }
 out<<"namespace mtb::blueprint_native::generated {\nusing Make=std::unique_ptr<Graph>(*)(Host&,Limits);\ninline const Make all[]={\n"<<table<<"};\n}\n";
 return out.flush()?0:1;
}
