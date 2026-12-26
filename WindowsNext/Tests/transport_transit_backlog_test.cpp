// SIM MAKE transit timetable: a line added to a running city starts now, and
// a gap between departures too short for one frame is refused up front.
// Before, either one made every later frame go over the 16-bus batch limit,
// so every advance was refused and the whole city stopped for good.
#include "../Source/Core/sim_make_runtime.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
using namespace mtb::transport;
static int failures=0;
static void check(bool ok,const char* what){if(!ok){++failures;std::printf("FAILED: %s\n",what);}}
static bool build(TransportWorld& w){
 return w.add_node({1,0,0,0})&&w.add_node({2,100,0,0})&&w.add_node({3,200,0,0})&&
  w.add_road({1,1,2,100,20,2,true})&&w.add_road({2,2,3,100,20,2,true});
}
int main(){
 // 1. A line added after 100 s with the default first departure (0).
 {
  TransportWorld w;check(build(w),"build world 1");
  TransitScheduler s;
  check(s.add_line(w,{1,1,3,2,0,15,40,true}),"first line");
  bool ok=true;for(int i=0;i<400;++i)ok=ok&&s.advance_frame(w,.25);
  check(ok,"100 s of frames");
  const auto before=s.departures();
  check(before==51,"first line sent one bus every 2 s, at 0 and 100 too");
  check(s.add_line(w,{2,1,3,1,0,15,40,true}),"line added at 100 s");
  check(s.lines()[1].next_departure==s.elapsed(),"late line starts now");
  check(s.advance_frame(w,.25),"next frame accepted");
  check(s.departures()==before+1,"late line sends one bus, not 100");
  ok=true;for(int i=0;i<40;++i)ok=ok&&s.advance_frame(w,.25);
  check(ok,"later frames accepted");
  // To 110.25 s: line 2 at 100, 101, ..., 110 (11); line 1, which already
  // left at 100, at 102, ..., 110 (5).
  check(s.departures()==before+11+5,"both lines keep their timetable");
 }
 // 2. A future first departure is kept, a past one at a non-zero time too.
 {
  TransportWorld w;check(build(w),"build world 2");
  TransitScheduler s;
  bool ok=true;for(int i=0;i<40;++i)ok=ok&&s.advance(w,.25);
  check(ok&&s.elapsed()==10,"10 s with no lines");
  check(s.add_line(w,{1,1,3,1,25,15,40,true}),"future line");
  check(s.lines()[0].next_departure==25,"future first departure kept");
  check(s.add_line(w,{2,1,3,1,3.5,15,40,true}),"past line");
  check(s.lines()[1].next_departure==10,"past first departure moved to now");
  check(s.advance(w,.25)&&s.departures()==1,"only the past line leaves now");
 }
 // 3. Gaps: 1/60 s is the shortest accepted.
 {
  TransportWorld w;check(build(w),"build world 3");
  TransitScheduler s;
  check(!s.add_line(w,{1,1,3,.001,0,15,40,true}),"0.001 s gap refused");
  check(!s.add_line(w,{1,1,3,1.0/61,0,15,40,true}),"1/61 s gap refused");
  check(!s.add_line(w,{1,1,3,0,0,15,40,true}),"zero gap refused");
  check(!s.add_line(w,{1,1,3,-1,0,15,40,true}),"negative gap refused");
  check(!s.add_line(w,{1,1,3,std::numeric_limits<double>::quiet_NaN(),0,15,40,true}),"NaN gap refused");
  check(s.lines().empty(),"nothing added");
  check(s.add_line(w,{1,1,3,1.0/60,0,15,40,true}),"1/60 s gap accepted");
  bool ok=true;std::uint64_t most=0,last=0;
  for(int i=0;i<400;++i){ok=ok&&s.advance_frame(w,.25);most=std::max(most,s.departures()-last);last=s.departures();}
  check(ok,"100 s of 0.25 s frames at the shortest gap");
  check(most<=16,"never more than 16 buses a frame");
  check(s.departures()>=6000&&s.departures()<=6001,"one bus every 1/60 s");
 }
 // 4. At 60 Hz the shortest gap sends one bus a frame; at 120 Hz every other.
 {
  TransportWorld w;check(build(w),"build world 4");
  TransitScheduler s;check(s.add_line(w,{1,1,3,1.0/60,0,15,40,true}),"60 Hz line");
  bool ok=true,one=true;
  for(int i=0;i<600;++i){const auto b=s.departures();ok=ok&&s.advance_frame(w,1.0/60);if(i&&s.departures()-b!=1)one=false;}
  check(ok&&one,"one bus each 60 Hz frame");
  TransportWorld w2;check(build(w2),"build world 4b");
  TransitScheduler h;check(h.add_line(w2,{1,1,3,1.0/60,0,15,40,true}),"120 Hz line");
  ok=true;for(int i=0;i<1200;++i)ok=ok&&h.advance_frame(w2,1.0/120);
  check(ok&&h.departures()>=600&&h.departures()<=601,"600 buses in 1200 frames at 120 Hz");
 }
 // 5. A switched-off line added late, then switched on, also starts then.
 {
  TransportWorld w;check(build(w),"build world 5");
  TransitScheduler s;
  bool ok=true;for(int i=0;i<200;++i)ok=ok&&s.advance(w,.25);
  check(s.add_line(w,{1,1,3,1,0,15,40,false}),"switched-off line");
  for(int i=0;i<200;++i)ok=ok&&s.advance(w,.25);
  check(ok&&s.departures()==0,"switched-off line sends nothing");
  check(s.set_enabled(1,true)&&s.advance(w,.25)&&s.departures()==1,"switched on: one bus");
 }
 // 6. Through SimMakeRuntime: a late line keeps the city moving.
 {
  SimMakeRuntime sim;check(build(sim.world()),"build runtime world");
  check(sim.transit().add_line(sim.world(),{1,1,3,5,0,15,40,true}),"runtime first line");
  bool ok=true;for(int i=0;i<240;++i)ok=ok&&sim.advance_frame(.25);
  check(ok,"60 s of runtime frames");
  check(sim.transit().add_line(sim.world(),{2,1,3,.5,0,15,40,true}),"runtime late line");
  const auto d=sim.transit().departures();
  check(sim.advance_frame(.25),"runtime frame after late line");
  check(sim.transit().departures()==d+1,"runtime late line sends one bus");
  double x=-1;for(const auto& v:sim.world().vehicles())if(v.id==1000000000ULL+d)x=v.x;
  check(x>0,"the new bus moved this frame");
  ok=true;for(int i=0;i<8;++i)ok=ok&&sim.advance_frame(.25);
  check(ok&&sim.transit().departures()==d+1+4,"half-second line keeps going");
 }
 if(failures){std::printf("%d failed checks\n",failures);return 1;}
 std::puts("transport_transit_backlog_test passed");
 return 0;
}
