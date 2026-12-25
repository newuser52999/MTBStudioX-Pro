#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
namespace mtb::sprites {
struct PlaybackState { double time_ms=0,speed=1; bool playing=false,looping=true; };
class Playback {
 double time_=0,speed_=1;
 bool playing_=false,loop_=true;
public:
 PlaybackState state()const{return {time_,speed_,playing_,loop_};}
 bool restore(const PlaybackState& value){if(!std::isfinite(value.time_ms)||value.time_ms<0||!std::isfinite(value.speed)||value.speed<0||value.speed>16)return false;time_=value.time_ms;speed_=value.speed;playing_=value.playing;loop_=value.looping;return true;}
 void play(){playing_=true;}
 void pause(){playing_=false;}
 void stop(){playing_=false;time_=0;}
 void set_loop(bool value){loop_=value;}
 bool set_speed(double value){if(!std::isfinite(value)||value<0||value>16)return false;speed_=value;return true;}
 bool playing()const{return playing_;}
 bool looping()const{return loop_;}
 double speed()const{return speed_;}
 bool seek(double value,double duration){
  if(!std::isfinite(value)||value<0||!std::isfinite(duration)||duration<=0)return false;
  if(loop_)time_=std::fmod(value,duration);
  else {time_=(std::min)(value,duration);if(time_>=duration)playing_=false;}
  return true;
 }
 double time_ms()const{return time_;}
 // Frame durations are whole milliseconds, but time grows by delta*speed a
 // frame, so 1000/60 ms steps leave rounding residue: 99.99999999999999 ms
 // shows frame 0 of a 100 ms frame one frame late, and a one-shot attack ran a
 // frame over (frame_countdown.hpp has the same fix for gameplay timers).
 // Within a microsecond of a whole millisecond counts as on it.
 static constexpr double snap_below_ms=1e-3;
 static double snap(double value){
  const double whole=std::round(value);
  return std::fabs(value-whole)<=snap_below_ms?whole:value;
 }
 bool step(double delta,double duration){
  if(!std::isfinite(delta)||delta<0||!std::isfinite(duration)||duration<=0)return false;
  double next=time_+delta*speed_;
  if(!std::isfinite(next))return false;
  if(delta>0)next=snap(next);
  if(loop_){time_=std::fmod(next,duration);if(duration-time_<=snap_below_ms)time_=0;}
  else if(next>=duration-snap_below_ms){time_=duration;playing_=false;}
  else time_=next;
  return true;
 }
 bool tick(double delta,double duration){return playing_?step(delta,duration):true;}
};
}
