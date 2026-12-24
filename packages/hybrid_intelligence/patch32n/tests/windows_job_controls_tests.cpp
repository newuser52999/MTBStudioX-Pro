#include "mtbx/hi/windows_job_controls.hpp"
#include <iostream>
#include <utility>
using namespace mtbx::hi::windows_job;
int main(){
 Limits l{};
 if(!validate_limits(l))return 1;
 auto bad=l;bad.process_memory_bytes=1024;
 if(validate_limits(bad))return 2;
 bad=l;bad.job_memory_bytes=bad.process_memory_bytes-1u;
 if(validate_limits(bad))return 3;
 bad=l;bad.process_user_time_100ns=0;
 if(validate_limits(bad))return 4;
 bad=l;bad.active_process_limit=2;
 if(validate_limits(bad))return 5;
 bad=l;bad.cpu_rate_percent=0;
 if(validate_limits(bad))return 6;
 bad=l;bad.cpu_rate_percent=101;
 if(validate_limits(bad))return 7;
 JobController job;
 if(job.valid())return 8;
#if defined(_WIN32)
 if(job.create(l)!=Status::Ok||!job.valid())return 9;
 Limits actual{};
 if(job.query(actual)!=Status::Ok||actual.active_process_limit!=1u||
    actual.cpu_rate_percent!=l.cpu_rate_percent||
    actual.process_memory_bytes!=l.process_memory_bytes)return 10;
 JobController moved(std::move(job));
 if(!moved.valid()||job.valid())return 11;
#else
 if(job.create(l)!=Status::PlatformUnsupported||job.valid())return 12;
#endif
 std::cout<<"windows_job_controls_tests: 12 checks passed\n";return 0;
}
