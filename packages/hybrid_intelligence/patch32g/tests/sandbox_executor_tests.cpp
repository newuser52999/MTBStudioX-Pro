#include "mtbx/hi/sandbox_executor.hpp"
#include <iostream>
using namespace mtbx::hi::sandbox;
int main() {
 Request r{};
 if(execute(r).status!=Status::InvalidRequest) return 1;
 r.workspace_root="/tmp";r.executable_relative_path="bin/test";\n if(execute(r).status!=Status::InvalidRequest) return 11;\n r.workspace_is_disposable=true;r.executable_relative_path="../etc/passwd";
 if(execute(r).status!=Status::InvalidRequest) return 2;
 r.executable_relative_path="bin/test";r.network_disabled=false;
 if(execute(r).status!=Status::InvalidRequest) return 3;
 r.network_disabled=true;r.limits.timeout_ms=0;
 if(execute(r).status!=Status::InvalidRequest) return 4;
 r.limits.timeout_ms=30000;r.limits.memory_bytes=1024;
 if(execute(r).status!=Status::InvalidRequest) return 5;
 r.limits.memory_bytes=64u*1024u*1024u;r.limits.process_count=0;
 if(execute(r).status!=Status::InvalidRequest) return 6;
 r.limits.process_count=8;r.limits.output_bytes=0;
 if(execute(r).status!=Status::InvalidRequest) return 7;
 r.limits.output_bytes=4096;r.arguments.resize(257);
 if(execute(r).status!=Status::InvalidRequest) return 8;
 r.arguments.clear();r.arguments.push_back(std::string(32769,'x'));
 if(execute(r).status!=Status::InvalidRequest) return 9;
 r.arguments.clear();r.working_directory="../";
 if(execute(r).status!=Status::InvalidRequest) return 10;
 std::cout<<"sandbox_executor_tests: 11 policy checks passed\n";
 return 0;
}
