#pragma once
#include <cmath>
#include <cstdint>
#include <limits>
namespace mtb::sprites {
class Playback {
 double time_=0,speed_=1;
 bool playing_=false,loop_=true;
public:
 void play(){playing_=true;}
 void pause(){playing_=false;}
 void stop(){playing_=false;time_=0;}
 void set_loop(bool value){loop_=value;}
 bool set_speed(double value){if(!std::isfinite(value)||value<0||value>16)return false;speed_=value;return true;}
 bool playing()const{return playing_;}
 double time_ms()const{return time_;}
 bool step(double delta,double duration){
  if(!std::isfinite(delta)||delta<0||!std::isfinite(duration)||duration<=0)return false;
  const double next=time_+delta*speed_;
  if(!std::isfinite(next))return false;
  if(loop_)time_=std::fmod(next,duration);
  else if(next>=duration){time_=duration;playing_=false;}
  else time_=next;
  return true;
 }
 bool tick(double delta,double duration){return playing_?step(delta,duration):true;}
};
}
