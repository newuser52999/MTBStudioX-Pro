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
 bad=r;bad.executable_relative_path=L"..\\outside.exe";if(validate_request(bad))return 4;
 bad=r;bad.working_directory_relative_path=L"C:\\Windows";if(validate_request(bad))return 5;
 bad=r;bad.arguments.resize(129u);if(validate_request(bad))return 6;
 bad=r;bad.limits.active_process_limit=2u;if(validate_request(bad))return 7;
#if defined(_WIN32)
 // Integration test requires an explicitly provisioned disposable workspace and test executable.
 std::cout<<"appcontainer_launcher_tests: 7 policy checks passed; runtime integration requires provisioned Windows fixture\n";
#else
 const auto result=execute(r);if(result.status!=Status::PlatformUnsupported)return 8;
 std::cout<<"appcontainer_launcher_tests: 8 checks passed\n";
#endif
 return 0;
}
