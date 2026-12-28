#pragma once
#include "preview_pacing.hpp"
#include <windows.h>

namespace mtb {
// A one-shot timer with a fixed time origin. This never changes the global
// timer resolution. The ordinary window timer remains the fallback.
class PreviewTimer {
 HANDLE timer_=nullptr;
 PreviewDeadlines deadlines_;
 bool armed_=false,failed_=false;
 void disable(){
  pause();
  if(timer_)CloseHandle(timer_);
  timer_=nullptr;
  failed_=true;
 }
public:
 PreviewTimer()=default;
 PreviewTimer(const PreviewTimer&)=delete;
 PreviewTimer& operator=(const PreviewTimer&)=delete;
 ~PreviewTimer(){if(timer_)CloseHandle(timer_);}
 bool failed()const{return failed_;}
 bool active()const{return deadlines_.running();}
 // The application may choose a finite custom or display-matched rate.
 // Call on the owner thread; a rate change cancels the previous one-shot.
 bool set_rate(PresentationRate rate){
  if(!rate.valid())return false;
  const auto old=deadlines_.rate();
  if(old.numerator==rate.numerator&&old.denominator==rate.denominator)return true;
  pause();
  return deadlines_.set_rate(rate);
 }
 bool overdue()const{return armed_&&deadlines_.overdue();}
 std::uint64_t skipped()const{return deadlines_.skipped();}
 void pause(){
  if(armed_)CancelWaitableTimer(timer_);
  deadlines_.pause();
  armed_=false;
 }
 HANDLE arm(){
  if(failed_)return nullptr;
  if(armed_)return timer_;
  if(!timer_){
   // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, absent in some older SDKs.
   constexpr DWORD high_resolution=0x00000002;
   timer_=CreateWaitableTimerExW(nullptr,nullptr,high_resolution,TIMER_MODIFY_STATE|SYNCHRONIZE);
   if(!timer_){disable();return nullptr;}
  }
  const auto delay=deadlines_.next(PreviewDeadlines::Clock::now());
  LARGE_INTEGER due{};
  // Relative Windows due time, rounded up to whole 100 ns units.
  due.QuadPart=-((delay.count()+99)/100);
  if(!SetWaitableTimer(timer_,&due,0,nullptr,nullptr,FALSE)){
   disable();
   return nullptr;
  }
  armed_=true;
  return timer_;
 }
 void consumed(bool signalled){
  if(!signalled)disable();
  else armed_=false;
 }
};
}
