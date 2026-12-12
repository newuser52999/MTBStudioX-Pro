#pragma once
#include <windows.h>
#include <chrono>
namespace mtb {
class CpuMonitor {
 using Clock=std::chrono::steady_clock;
 Clock::time_point previous_{};
 ULONGLONG ticks_=0;
 bool initialized_=false;
 static ULONGLONG ticks(FILETIME t){ULARGE_INTEGER u{};u.LowPart=t.dwLowDateTime;u.HighPart=t.dwHighDateTime;return u.QuadPart;}
public:
 void reset(){previous_={};ticks_=0;initialized_=false;}
 double sample(){
  FILETIME created{},exited{},kernel{},user{};
  if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)){reset();return -1;}
  const auto now=Clock::now();const auto total=ticks(kernel)+ticks(user);
  const DWORD n=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
  double result=-1;
  if(initialized_&&n&&total>=ticks_){
   const double seconds=std::chrono::duration<double>(now-previous_).count();
   if(seconds>0)result=100.0*double(total-ticks_)*1e-7/(seconds*n);
   if(result>100)result=100;
  }
  previous_=now;ticks_=total;initialized_=true;return result;
 }
};
}
