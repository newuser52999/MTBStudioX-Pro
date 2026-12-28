#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <limits>
#include <optional>

namespace mtb {
// Rational presentation rate. A nanosecond clock can represent rates
// from 1 frame/s up to one frame/ns. No gameplay tick rate is changed.
struct PresentationRate {
 std::uint32_t numerator=60,denominator=1;
 constexpr bool valid()const{
  return denominator!=0&&numerator>=denominator&&
         std::uint64_t(numerator)<=1000000000ull*denominator;
 }
};
// Practical GUI presets; future/custom rational modes are not restricted
// to this list. Display and Unlimited are separate mode choices.
inline constexpr std::array<std::uint32_t,12> kPresentationPresets{
 24,25,30,50,60,90,120,144,165,180,240,320
};
enum class PresentationMode { Display, Fixed, Unlimited };
struct PresentationChoice {
 PresentationMode mode=PresentationMode::Display;
 PresentationRate fixed{};
 constexpr bool valid()const{
  switch(mode){
   case PresentationMode::Display:case PresentationMode::Unlimited:return true;
   case PresentationMode::Fixed:return fixed.valid();
  }
  return false;
 }
 // Unlimited deliberately has no deadline; queue/back-pressure and OS
 // presentation rules still apply. Never feed it into a Windows timer.
 constexpr bool limited()const{return mode!=PresentationMode::Unlimited;}
 constexpr std::optional<PresentationRate> cap(PresentationRate display={})const{
  if(!valid()||!limited())return std::nullopt;
  return mode==PresentationMode::Fixed?fixed:(display.valid()?display:PresentationRate{});
 }
};

// Schedule at most one update per rational frame slot, anchored to the
// first arm. Integer carry avoids a cumulative rounding error at e.g.
// 240 Hz or 60000/1001 Hz. Long stalls skip missed slots without drawing
// them. The caller must still wait for the renderer's actual readiness.
class PreviewDeadlines {
public:
 using Clock=std::chrono::steady_clock;
 using Ns=std::chrono::nanoseconds;
 static constexpr Ns period{16666667}; // nominal legacy 60 Hz interval
private:
 using U=std::uint64_t;
 using I=std::int64_t;
 static constexpr U max_u=(std::numeric_limits<U>::max)();
 static constexpr I max_i=(std::numeric_limits<I>::max)();
 PresentationRate rate_{};
 U whole_=16666666,remainder_=40,phase_=59;
 I due_=0,last_=0;
 bool running_=false;
 U skipped_=0;
 static I stamp(Clock::time_point t){
  return std::chrono::duration_cast<Ns>(t.time_since_epoch()).count();
 }
 static U add(U a,U b){return b>max_u-a?max_u:a+b;}
 // Exact elapsed ns for n slots; split before multiplying to avoid
 // relying on a compiler-specific 128-bit type. Only saturate when the
 // duration itself exceeds the representable unsigned range.
 U delta(U n)const{
  const U d=rate_.numerator,q=n/d,r=n%d;
  const U carry=q*remainder_+(r*remainder_+phase_)/d;
  return n>max_u/whole_?max_u:add(n*whole_,carry);
 }
 U next_span()const{return whole_+(phase_+remainder_>=rate_.numerator?1u:0u);}
 void progress(U n){
  if(n==1){
   phase_+=remainder_;
   if(phase_>=rate_.numerator)phase_-=rate_.numerator;
  }else phase_=((n%rate_.numerator)*remainder_+phase_)%rate_.numerator;
 }
 void add_skips(U n){skipped_=add(skipped_,n);}
 Ns arm(I now,U n,I anchor){
  const U span=n==1?next_span():delta(n);
  progress(n);
  // Compute a delay relative to now before converting to signed storage.
  const U late=static_cast<U>(now)-static_cast<U>(anchor);
  const U delay=span>late?span-late:1;
  // Degenerate time_point values at the signed limit cannot hold the next
  // deadline; disarm rather than overflow. Real steady clocks won't reach it.
  if(delay>static_cast<U>(max_i)-static_cast<U>(now)){
   running_=false;
   return Ns{1};
  }
  due_=now+static_cast<I>(delay); // delay <= one second for valid rates
  return Ns{static_cast<I>(delay)};
 }
public:
 bool running()const{return running_;}
 bool overdue(Clock::time_point now=Clock::now())const{
  const I t=stamp(now);
  return running_&&t>=due_&&static_cast<U>(t)-static_cast<U>(due_)>=100000000ull;
 }
 U skipped()const{return skipped_;}
 PresentationRate rate()const{return rate_;}
 void pause(){running_=false;}
 bool set_rate(PresentationRate r){
  if(!r.valid())return false;
  if(r.numerator==rate_.numerator&&r.denominator==rate_.denominator)return true;
  rate_=r;
  const U ticks=1000000000ull*r.denominator;
  whole_=ticks/r.numerator;
  remainder_=ticks%r.numerator;
  pause();
  return true;
 }
 Ns next(Clock::time_point time){
  const I now=stamp(time);
  if(!running_||now<last_){
   phase_=rate_.numerator-1;
   running_=true;
   last_=now;
   return arm(now,1,now);
  }
  last_=now;
  // Normally next() follows a consumed one-shot. An early request must
  // not advance phase and lose a slot.
  if(now<due_)return Ns{static_cast<I>(static_cast<U>(due_)-static_cast<U>(now))};
  const U late=static_cast<U>(now)-static_cast<U>(due_);
  if(next_span()>late)return arm(now,1,due_);
  // Find the first future deadline. The upper bound uses the minimum
  // interval, so the search is logarithmic even after a prolonged stall.
  U lo=1,hi=add(late/whole_,1);
  while(lo<hi){
   const U mid=lo+(hi-lo)/2;
   if(delta(mid)>late)hi=mid;
   else lo=mid+1;
  }
  add_skips(lo-1);
  return arm(now,lo,due_);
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
