#include "../Source/Core/preview_clock_trial.hpp"
#include "../Source/Core/preview_pacing.hpp"
#include "../Source/Core/frame_history.hpp"
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)

int main(){
 using Gate=mtb::PreviewPacing;
 using Poll=Gate::Poll;
 using namespace std::chrono;
 auto now=Gate::Clock::time_point{};
 mtb::PreviewDeadlines clock;
 const auto period=clock.period;
 CHECK(!clock.running()&&clock.next(now)==period);
 CHECK(!clock.overdue(now+period+milliseconds(99))&&clock.overdue(now+period+milliseconds(100)));
 for(int i=1;i<100000;++i){
  const auto jitter=nanoseconds((i*173)%1000000);
  CHECK(clock.next(now+period*i+jitter)==period-jitter);
 }
 CHECK(clock.skipped()==0);
 CHECK(clock.next(now+period*100004)==period&&clock.skipped()==4);
 CHECK(clock.next(now+period*100005+milliseconds(5))==period-milliseconds(5));
 clock.pause();
 CHECK(!clock.running()&&clock.next(now+hours(1))==period&&clock.skipped()==4);
 CHECK(clock.next(now)==period);
 // Real-time promotion requires both fewer late updates and lower
 // total excess. A paused, interrupted or healthy animation stays ordinary.
 using Trial=mtb::PreviewClockTrial;
 using Phase=Trial::Phase;
 Trial trial;
 auto stamp=now;
 auto sample=[&](unsigned count,int ms){
  while(count--){
   stamp+=milliseconds(ms);
   trial.tick(stamp,trial.precise());
  }
 };
 sample(61,16);
 CHECK(trial.phase()==Phase::Observe);
 sample(5,30);sample(55,17);
 CHECK(!trial.precise());
 sample(6,30);sample(54,17);
 CHECK(trial.phase()==Phase::Test);
 sample(60,16);
 CHECK(trial.phase()==Phase::Precise);
 sample(60,30);
 CHECK(trial.phase()==Phase::Precise);
 sample(60,17);
 sample(60,30);
 CHECK(trial.phase()==Phase::Precise);
 sample(60,30);
 CHECK(trial.phase()==Phase::Rest);
 CHECK(trial.tests()==1&&trial.wins()==1&&trial.stops()==1);
 trial.pause();
 sample(60,30);
 CHECK(trial.phase()==Phase::Rest);
 stamp+=seconds(30);
 sample(61,30);
 CHECK(trial.phase()==Phase::Test);
 sample(60,26); // Lower excess alone is insufficient.
 CHECK(trial.phase()==Phase::Rest);
 stamp+=seconds(30);
 sample(61,30);
 sample(59,30);sample(1,25); // One fewer late tick alone is insufficient.
 CHECK(trial.phase()==Phase::Rest);
 stamp+=seconds(30);
 sample(61,30);
 sample(59,16);
 trial.pause();
 CHECK(!trial.precise());
 sample(60,30);
 CHECK(!trial.precise());
 sample(1,30);
 CHECK(trial.precise());
 sample(1,251);
 CHECK(!trial.precise());
 sample(61,30);
 trial.tick(stamp+milliseconds(16),false);
 CHECK(!trial.precise());
 sample(61,30);
 CHECK(trial.precise());
 trial.tick(now,true);
 CHECK(!trial.precise());
 std::cout<<"PASS clock baseline, improvement, stability, regression, interruption, cooldown and fallback\n";
 Gate gate;
 CHECK(gate.admit(Poll::Busy,now)&&!gate.waiting());
 gate.reset(true);
 CHECK(!gate.admit(Poll::Busy,now)&&gate.waiting());
 CHECK(!gate.admit(Poll::Busy,now+milliseconds(5)));
 CHECK(gate.deferrals()==1&&gate.coalesced()==1);
 CHECK(!gate.overdue(now+milliseconds(99))&&gate.overdue(now+milliseconds(100)));
 CHECK(gate.admit(Poll::Ready,now+milliseconds(11))&&!gate.waiting());
 CHECK(!gate.needs_signal()&&gate.admit(Poll::Busy,now+milliseconds(11)));
 CHECK(gate.consume_delay()==11&&gate.consume_delay()==0);
 // A hold, cancelled request or declined recorder cannot consume a permit.
 gate.cancel();
 CHECK(!gate.needs_signal()&&gate.admit(Poll::Busy,now));
 gate.submitted();
 CHECK(gate.needs_signal()&&!gate.admit(Poll::Busy,now));
 gate.cancel();
 CHECK(!gate.waiting()&&gate.needs_signal());
 CHECK(!gate.admit(Poll::Busy,now+seconds(1)));
 CHECK(gate.admit(Poll::Ready,now+seconds(1)+milliseconds(99)));
 CHECK(gate.enabled()&&gate.consume_delay()==99);
 gate.submitted();
 CHECK(!gate.admit(Poll::Busy,now));
 CHECK(gate.admit(Poll::Busy,now+Gate::limit)&&!gate.enabled());
 CHECK(gate.consume_delay()==100&&!gate.waiting()&&gate.admit(Poll::Busy,now));
 gate.reset(true);
 CHECK(!gate.admit(Poll::Busy,now));
 CHECK(gate.admit(Poll::Ready,now-milliseconds(1))&&!gate.enabled());
 gate.reset(true);
 CHECK(!gate.admit(Poll::Busy,now));
 // A modal dialog can delay delivery of a perfectly healthy signal.
 CHECK(gate.admit(Poll::Ready,now+seconds(2))&&gate.enabled());
 CHECK(gate.consume_delay()==2000);
 gate.reset(true);
 CHECK(gate.admit(Poll::Failed,now)&&!gate.enabled());
 gate.reset(true);
 CHECK(!gate.admit(Poll::Busy,now));
 CHECK(gate.admit(Poll::Failed,now+milliseconds(5))&&!gate.enabled());
 CHECK(gate.consume_delay()==5&&!gate.waiting());

 mtb::FrameHistory history;
 CHECK(history.presented(1,2,1,false,false,{1,1},{100,0,0,0,true,7,6,9,true,4}));
 CHECK(!history.presented(1,1,1,false,false,{},{105}));
 CHECK(!history.presented(2,1,1,true,false,{},{110}));
 CHECK(!history.presented(3,1,1,false,true,{},{115}));
 CHECK(history.presented(4,2,1,false,false,{},{120,6,1,1,true,8,0,0}));
 CHECK(history.presented(5,2,1,false,false,{},{119,0,1,1,false}));
 std::ostringstream csv;
 CHECK(history.export_cadence(csv));
 CHECK(csv.str()=="frame,frame_ms,sequence,interval_ms,ready_ms,paced,deferred,coalesced,last_present,displayed_present,refresh_count,precise,skipped_slots\n"
                 "1,2,1,,0,1,0,0,7,6,9,1,4\n2,2,2,20,6,1,1,1,8,,,0,0\n3,2,3,,0,0,1,1,,,,0,0\n");
 history.reset();
 for(unsigned i=1;i<=300;++i)history.add(2,0,{},{double(i)*16,0,0,0,true});
 std::ostringstream wrapped;
 CHECK(history.export_cadence(wrapped)&&wrapped.str().find("\n1,2,61,16,0,1,0,0,,,,0,0\n")!=std::string::npos);
 CHECK(wrapped.str().find("\n240,2,300,16,0,1,0,0,,,,0,0\n")!=std::string::npos);
 std::cout<<"PASS preview admission, coalescing, timeouts, cadence, missing counters and rolling export\n";
}
