#include "mtbx/hi/appcontainer_launcher.hpp"
#include <iostream>
using namespace mtbx::hi::appcontainer;
int main(){
 Request r{};r.explicitly_approved=true;r.workspace_is_disposable=true;
 r.workspace_root=L"/tmp/MTB/Disposable";r.executable_relative_path=L"bin/experiment.exe";
 r.profile_name=L"MTBStudioXPro.Test.Run001";
 if(!validate_request(r))return 1;
 std::vector<wchar_t> block;
 if(!build_environment_block({},block)||block.size()!=2u||block[0]!=L'\\0'||block[1]!=L'\\0')return 2;
 const std::vector<EnvironmentVariable> good={{L"PATH",L"C:\\toolchain\\bin"},{L"INCLUDE",L"C:\\sdk\\include"}};
 if(!build_environment_block(good,block)||block.empty()||block.back()!=L'\\0')return 3;
 if(block.size()<2u||block[block.size()-2u]!=L'\\0')return 4;
 if(block.size()<8u||block[0]!=L'I'||block[1]!=L'N')return 5;
 auto badenv=std::vector<EnvironmentVariable>{{L"PATH",L"a"},{L"path",L"b"}};
 if(build_environment_block(badenv,block))return 6;
 badenv={{L"API_TOKEN",L"secret"}};if(build_environment_block(badenv,block))return 7;
 badenv={{L"PATH=API_TOKEN",L"bad"}};if(build_environment_block(badenv,block))return 8;
 badenv={{L"PATH",std::wstring(8193u,L'x')}};if(build_environment_block(badenv,block))return 9;
 badenv={{L"PATH",std::wstring(1u,L'\\0')}};if(build_environment_block(badenv,block))return 10;
 auto bad=r;bad.environment={{L"API_TOKEN",L"secret"}};if(validate_request(bad))return 11;
 bad=r;bad.environment.resize(29u);if(validate_request(bad))return 12;
 bad=r;bad.timeout_ms=0u;if(validate_request(bad))return 13;
 bad=r;bad.profile_name=L"bad/name";if(validate_request(bad))return 14;
 bad=r;bad.executable_relative_path=L"../outside.exe";if(validate_request(bad))return 15;
 bad=r;bad.working_directory_relative_path=L"/Windows";if(validate_request(bad))return 16;
 bad=r;bad.arguments.resize(129u);if(validate_request(bad))return 17;
 bad=r;bad.limits.active_process_limit=2u;if(validate_request(bad))return 18;
 auto unapproved=r;unapproved.explicitly_approved=false;
 if(execute(unapproved).status!=Status::ApprovalRequired)return 19;
 auto persistent=r;persistent.workspace_is_disposable=false;
 if(execute(persistent).status!=Status::NotDisposable)return 20;
#if defined(_WIN32)
 std::cout<<"appcontainer_launcher_tests: 20 policy checks passed; runtime fixture pending\\n";
#else
 if(execute(r).status!=Status::PlatformUnsupported)return 21;
 std::cout<<"appcontainer_launcher_tests: 21 checks passed\\n";
#endif
 return 0;
}
