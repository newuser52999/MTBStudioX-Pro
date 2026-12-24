#include "../../WindowsNext/Source/Core/local_ai_runtime.hpp"
#include <iostream>

int main(int argc,char** argv){
 if(argc<3){
  std::cerr<<"Usage: ask_build INDEX QUESTION\n";
  return 2;
 }
 mtb::ai::LocalAiRuntime runtime;
 runtime.learning().set_build_history(std::filesystem::u8path(argv[1]));
 mtb::ai::AiTaskRequest request;
 request.max_context_hits=1;
 request.prompt=argv[2];
 for(int i=3;i<argc;++i)request.prompt+=" "+std::string(argv[i]);
 const auto reply=runtime.execute(request,false);
 if(reply.local_evidence_ids.empty()){
  std::cerr<<"No matching recovery. Include the test, file, or diagnostic code.\n";
  return 1;
 }
 std::cout<<reply.text<<"\n"<<reply.provenance<<" | "<<reply.local_evidence_ids.front()<<"\n";
 return 0;
}
