#pragma once
#include <chrono>

namespace mtb {
// Compare admitted animation ticks (including holds and DXGI deferral).
// Frame changes depend on artwork and speed, so do not use them as ticks.
class PreviewClockTrial {
public:
 using Clock=std::chrono::steady_clock;
 enum class Phase { Observe, Test, Precise, Rest };
 static constexpr unsigned window=60;
private:
 struct Sample {
  unsigned ticks=0,late=0;
  double excess=0;
  void add(double ms){
   ++ticks;
   if(ms>25)++late;
   if(ms>16.667)excess+=ms-16.667;
  }
  bool improves(const Sample& other)const{
   return late<other.late&&excess<=other.excess*.8;
  }
 };
 Phase phase_=Phase::Observe;
 Sample current_{},reference_{};
 unsigned poor_=0,tests_=0,wins_=0,stops_=0;
 Clock::time_point previous_{},retry_{};
 bool started_=false;
 void rest(Clock::time_point now){
  ++stops_;
  phase_=Phase::Rest;
  retry_=now+std::chrono::seconds(30);
  poor_=0;
 }
public:
 unsigned tests()const{return tests_;}
 unsigned wins()const{return wins_;}
 unsigned stops()const{return stops_;}
 Phase phase()const{return phase_;}
 bool precise()const{return phase_==Phase::Test||phase_==Phase::Precise;}
 void pause(){
  started_=false;
  current_={};
  poor_=0;
  if(phase_!=Phase::Rest)phase_=Phase::Observe;
 }
 void tick(Clock::time_point now,bool precise_clock){
  using namespace std::chrono;
  if(phase_==Phase::Rest){
   if(now<retry_)return;
   phase_=Phase::Observe;
   started_=false;
  }
  if(precise_clock!=precise()||
     (started_&&(now<=previous_||now-previous_>milliseconds(250))))pause();
  if(!started_){
   // A last precise tick after interruption cannot seed the window timer.
   started_=!precise_clock;
   previous_=now;
   return;
  }
  current_.add(duration<double,std::milli>(now-previous_).count());
  previous_=now;
  if(current_.ticks<window)return;
  if(phase_==Phase::Observe){
   if(current_.late>=6){
    reference_=current_;
    ++tests_;
    phase_=Phase::Test;
   }
  }else if(current_.improves(reference_)){
   if(phase_==Phase::Test)++wins_;
   phase_=Phase::Precise;
   poor_=0;
  }else if(phase_==Phase::Test||++poor_>=2)rest(now);
  current_={};
 }
};
}
