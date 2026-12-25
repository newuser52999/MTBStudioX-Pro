#pragma once
#include <chrono>
#include <cstdint>

namespace mtb {
// Schedule at most one update per 60 Hz slot. Late ticks advance to
// the next future slot in constant time, without a burst of catch-up draws.
class PreviewDeadlines {
public:
 using Clock=std::chrono::steady_clock;
 using Ns=std::chrono::nanoseconds;
 static constexpr Ns period{16666667};
private:
 Clock::time_point due_{};
 bool running_=false;
 std::uint64_t skipped_=0;
public:
 bool running()const{return running_;}
 bool overdue(Clock::time_point now=Clock::now())const{
  return running_&&now>=due_+std::chrono::milliseconds(100);
 }
 std::uint64_t skipped()const{return skipped_;}
 void pause(){running_=false;}
 Ns next(Clock::time_point now){
  if(!running_||now<due_-period){
   due_=now+period;
   running_=true;
  }else{
   due_+=period;
   if(due_<=now){
    const auto missed=(now-due_)/period+1;
    skipped_+=missed;
    due_+=period*missed;
   }
  }
  return std::chrono::duration_cast<Ns>(due_-now);
 }
};

// The DXGI signal permits the next presentation. It cannot prove completion
// of a command list. The ordinary draw fence remains mandatory for reuse.
class PreviewPacing {
public:
 using Clock=std::chrono::steady_clock;
 enum class Poll { Ready, Busy, Failed };
 static constexpr auto limit=std::chrono::milliseconds(100);
private:
 bool enabled_=false,permit_=false,pending_=false;
 Clock::time_point requested_{};
 double delay_=0;
 std::uint64_t deferrals_=0,coalesced_=0;
 void finish(Clock::time_point now){
  if(pending_&&now>requested_)delay_=std::chrono::duration<double,std::milli>(now-requested_).count();
  pending_=false;
 }
public:
 void reset(bool enabled){*this={};enabled_=enabled;}
 bool enabled()const{return enabled_;}
 bool waiting()const{return pending_;}
 bool overdue(Clock::time_point now=Clock::now())const{
  return pending_&&(now<requested_||now-requested_>=limit);
 }
 bool needs_signal()const{return enabled_&&!permit_;}
 double consume_delay(){const auto delay=delay_;delay_=0;return delay;}
 std::uint64_t deferrals()const{return deferrals_;}
 std::uint64_t coalesced()const{return coalesced_;}
 void cancel(){pending_=false;delay_=0;}
 void submitted(){permit_=false;}
 // After an error or an unresponsive handle, revert to synchronized
 // presentation for this swap chain. Never stall the message loop.
 bool admit(Poll poll,Clock::time_point now=Clock::now()){
  if(!needs_signal())return true;
  delay_=0;
  if(poll==Poll::Failed||(pending_&&(now<requested_||(poll==Poll::Busy&&now-requested_>=limit)))){
   finish(now);
   enabled_=false;
   return true;
  }
  if(poll==Poll::Ready){
   finish(now);
   permit_=true;
   return true;
  }
  if(!pending_){
   pending_=true;
   requested_=now;
   ++deferrals_;
  }else ++coalesced_;
  return false;
 }
};
}
