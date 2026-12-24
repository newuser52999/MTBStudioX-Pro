#include "mtbx/hi/appcontainer_launcher.hpp"
#include <iostream>
using namespace mtbx::hi::appcontainer;
int main(){
 Request r{};r.explicitly_approved=true;r.workspace_is_disposable=true;
 r.workspace_root=L"/tmp/MTB/Disposable";r.executable_relative_path=L"bin/experiment.exe";
 r.profile_name=L"MTBStudioXPro.Test.Run001";
 if(!validate_request(r))return 1;
 auto bad=r;bad.timeout_ms=0u;if(validate_request(bad))return 2;
 bad=r;bad.profile_name=L"bad/name";if(validate_request(bad))return 3;
 bad=r;bad.executable_relative_path=L"../outside.exe";if(validate_request(bad))return 4;
 bad=r;bad.working_directory_relative_path=L"/Windows";if(validate_request(bad))return 5;
 bad=r;bad.arguments.resize(129u);if(validate_request(bad))return 6;
 bad=r;bad.limits.active_process_limit=2u;if(validate_request(bad))return 7;
 auto unapproved=r;unapproved.explicitly_approved=false;
 if(execute(unapproved).status!=Status::ApprovalRequired)return 8;
 auto persistent=r;persistent.workspace_is_disposable=false;
 if(execute(persistent).status!=Status::NotDisposable)return 9;
#if defined(_WIN32)
 std::cout<<"appcontainer_launcher_tests: 9 policy checks passed; runtime fixture pending\\n";
#else
 if(execute(r).status!=Status::PlatformUnsupported)return 10;
 std::cout<<"appcontainer_launcher_tests: 10 checks passed\\n";
#endif
 return 0;
}
