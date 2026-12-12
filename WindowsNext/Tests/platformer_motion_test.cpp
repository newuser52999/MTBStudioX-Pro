#include "../Source/Core/platformer_motion.hpp"
#include <cmath>
int main(){
 using namespace mtb::platformer;
 Motion s;Tuning t;
 s.grounded=true;step(s,t,{1,true,false},0.016);
 if(s.grounded||s.vy>=0||s.x<=0)return 1;
 s.grounded=false;s.vy=0;s.coyote_left=0.05;step(s,t,{0,true,false},0.016);
 if(s.vy>=0||s.coyote_left!=0)return 2;
 s.grounded=false;s.coyote_left=0;s.vy=2;s.has_double_jump=true;s.double_jump_available=true;
 step(s,t,{0,true,false},0.016);
 if(s.vy>=0||s.double_jump_available)return 3;
 s.grounded=false;s.coyote_left=0;s.vy=3;s.jump_buffer_left=0;
 step(s,t,{0,true,false},0.016);
 if(s.vy<=0)return 4; // third jump blocked
 Motion b;b.grounded=false;step(b,t,{0,true,false},0.016);
 if(b.jump_buffer_left<=0)return 5;
 b.grounded=true;step(b,t,{0,false,false},0.016);
 if(b.vy>=0)return 6;
 Motion d;d.grounded=true;step(d,t,{1,false,true},0.016);
 if(d.dash_left<=0||d.vx!=t.dash_speed||d.can_dash)return 7;
 const double previous_x=d.x;step(d,t,{1,false,true},0.016);
 if(d.vx!=t.dash_speed||d.x<=previous_x)return 8;
 Motion invalid;step(invalid,t,{1,true,true},-1);
 if(invalid.x!=0||invalid.jump_buffer_left!=0)return 9;
 Motion malformed;step(malformed,t,{std::nan(""),false,false},0.016);
 if(!std::isfinite(malformed.x)||malformed.vx!=0)return 10;
 return 0;
}
