#include "mtbx/hi/windows_job_controls.hpp"
#include <limits>
#include <utility>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#endif
namespace mtbx::hi::windows_job {
bool validate_limits(const Limits& l) noexcept {
 return l.process_memory_bytes>=16ull*1024ull*1024ull&&
  l.job_memory_bytes>=l.process_memory_bytes&&
  l.job_memory_bytes<=static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())&&
  l.process_memory_bytes<=static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())&&
  l.process_user_time_100ns>0u&&l.active_process_limit==1u&&
  l.cpu_rate_percent>=1u&&l.cpu_rate_percent<=100u;
}
JobController::~JobController() noexcept {
#if defined(_WIN32)
 if(handle_)CloseHandle(static_cast<HANDLE>(handle_));
#endif
 handle_=nullptr;
}
JobController::JobController(JobController&& other) noexcept:handle_(other.handle_){other.handle_=nullptr;}
JobController& JobController::operator=(JobController&& other) noexcept {
 if(this==&other)return *this;
#if defined(_WIN32)
 if(handle_)CloseHandle(static_cast<HANDLE>(handle_));
#endif
 handle_=other.handle_;other.handle_=nullptr;return *this;
}
Status JobController::create(const Limits& limits) noexcept {
 if(!validate_limits(limits))return Status::InvalidLimits;
#if defined(_WIN32)
 if(handle_)return Status::CreateFailed;
 HANDLE job=CreateJobObjectW(nullptr,nullptr);
 if(!job)return Status::CreateFailed;
 JOBOBJECT_EXTENDED_LIMIT_INFORMATION ext{};
 ext.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|
  JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION|JOB_OBJECT_LIMIT_ACTIVE_PROCESS|
  JOB_OBJECT_LIMIT_PROCESS_MEMORY|JOB_OBJECT_LIMIT_JOB_MEMORY|
  JOB_OBJECT_LIMIT_PROCESS_TIME;
 ext.BasicLimitInformation.ActiveProcessLimit=limits.active_process_limit;
 ext.BasicLimitInformation.PerProcessUserTimeLimit.QuadPart=
  static_cast<LONGLONG>(limits.process_user_time_100ns);
 ext.ProcessMemoryLimit=static_cast<SIZE_T>(limits.process_memory_bytes);
 ext.JobMemoryLimit=static_cast<SIZE_T>(limits.job_memory_bytes);
 if(!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&ext,sizeof(ext))){
  CloseHandle(job);return Status::ConfigureFailed;
 }
 JOBOBJECT_CPU_RATE_CONTROL_INFORMATION cpu{};
 cpu.ControlFlags=JOB_OBJECT_CPU_RATE_CONTROL_ENABLE|JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;
 cpu.CpuRate=limits.cpu_rate_percent*100u;
 if(!SetInformationJobObject(job,JobObjectCpuRateControlInformation,&cpu,sizeof(cpu))){
  CloseHandle(job);return Status::ConfigureFailed;
 }
 handle_=job;return Status::Ok;
#else
 (void)limits;return Status::PlatformUnsupported;
#endif
}
Status JobController::assign_suspended_process(void* process) noexcept {
 if(!handle_||!process)return Status::AssignFailed;
#if defined(_WIN32)
 return AssignProcessToJobObject(static_cast<HANDLE>(handle_),static_cast<HANDLE>(process))?
  Status::Ok:Status::AssignFailed;
#else
 return Status::PlatformUnsupported;
#endif
}
Status JobController::terminate(std::uint32_t code) noexcept {
 if(!handle_)return Status::TerminateFailed;
#if defined(_WIN32)
 return TerminateJobObject(static_cast<HANDLE>(handle_),code)?Status::Ok:Status::TerminateFailed;
#else
 (void)code;return Status::PlatformUnsupported;
#endif
}
bool JobController::valid() const noexcept {
#if defined(_WIN32)
 return handle_!=nullptr;
#else
 return false;
#endif
}
Status JobController::query(Limits& out) const noexcept {
 if(!handle_)return Status::QueryFailed;
#if defined(_WIN32)
 JOBOBJECT_EXTENDED_LIMIT_INFORMATION ext{};
 if(!QueryInformationJobObject(static_cast<HANDLE>(handle_),JobObjectExtendedLimitInformation,&ext,sizeof(ext),nullptr))
  return Status::QueryFailed;
 JOBOBJECT_CPU_RATE_CONTROL_INFORMATION cpu{};
 if(!QueryInformationJobObject(static_cast<HANDLE>(handle_),JobObjectCpuRateControlInformation,&cpu,sizeof(cpu),nullptr))
  return Status::QueryFailed;
 if((cpu.ControlFlags&JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP)==0u||cpu.CpuRate==0u||
    cpu.CpuRate>10000u||ext.BasicLimitInformation.ActiveProcessLimit!=1u)
  return Status::QueryFailed;
 Limits candidate{};
 candidate.process_memory_bytes=static_cast<std::uint64_t>(ext.ProcessMemoryLimit);
 candidate.job_memory_bytes=static_cast<std::uint64_t>(ext.JobMemoryLimit);
 candidate.process_user_time_100ns=static_cast<std::uint64_t>(ext.BasicLimitInformation.PerProcessUserTimeLimit.QuadPart);
 candidate.active_process_limit=ext.BasicLimitInformation.ActiveProcessLimit;
 candidate.cpu_rate_percent=cpu.CpuRate/100u;
 if(!validate_limits(candidate))return Status::QueryFailed;
 out=candidate;return Status::Ok;
#else
 (void)out;return Status::PlatformUnsupported;
#endif
}
const char* status_name(Status s) noexcept {
 switch(s){case Status::Ok:return "Ok";case Status::InvalidLimits:return "InvalidLimits";
 case Status::CreateFailed:return "CreateFailed";case Status::ConfigureFailed:return "ConfigureFailed";
 case Status::QueryFailed:return "QueryFailed";case Status::AssignFailed:return "AssignFailed";
 case Status::TerminateFailed:return "TerminateFailed";case Status::PlatformUnsupported:return "PlatformUnsupported";}
 return "PlatformUnsupported";
}
}
