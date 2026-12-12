#include "../Source/Core/sim_make_ai_policy.hpp"
int main(){
 using namespace mtb::sim_make;
 AiPolicy policy;
 if(policy.enabled()||policy.research_enabled()||policy.provider()!=AiProvider::None)return 1;
 if(policy.set_research_enabled(true)||policy.record_source({"https://example.test/a","1","ref"}))return 2;
 if(policy.configure(AiProvider::Remote,true,false)||!policy.configure(AiProvider::Local,true,false))return 3;
 if(!policy.set_research_enabled(true)||!policy.record_source({"https://example.test/a","v1","Docs"}))return 4;
 if(policy.record_source({"https://example.test/a","v1","Docs"})||policy.sources().size()!=1)return 5;
 if(!policy.configure(AiProvider::None,false,false)||policy.research_enabled()||!policy.sources().empty())return 6;
 if(!policy.configure(AiProvider::Remote,true,true)||!policy.enabled()||!policy.online_enabled())return 7;
 return 0;
}
