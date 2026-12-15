// Build step of native_blueprint_parity_test: writes the C++ for every graph
// in native_blueprint_graphs.hpp, and a table of the results.
#include "native_blueprint_graphs.hpp"
#include <cstdio>
#include <fstream>

int main(int argc,char** argv){
 if(argc!=2)return 2;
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
