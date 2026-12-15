#include "../Source/Core/platformer_motion.hpp"
#include <cmath>
#include <limits>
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
 // Invalid tuning must be rejected without partially mutating motion.
 Motion unchanged;unchanged.grounded=true;unchanged.x=3.0;unchanged.vx=1.0;
 const Motion before=unchanged;
 Tuning invalid_tuning=t;invalid_tuning.acceleration=-1.0;
 step(unchanged,invalid_tuning,{1,true,true},0.016);
 if(unchanged.x!=before.x||unchanged.vx!=before.vx||
    unchanged.grounded!=before.grounded||unchanged.jump_buffer_left!=before.jump_buffer_left)return 11;
 invalid_tuning=t;invalid_tuning.gravity=std::nan("");
 step(unchanged,invalid_tuning,{1,true,false},0.016);
 if(unchanged.x!=before.x||unchanged.vy!=before.vy)return 12;
 if(!valid_tuning(t)||!valid_motion(unchanged))return 13;
 unchanged.vy=std::numeric_limits<double>::infinity();
 if(valid_motion(unchanged))return 14;
 return 0;
}
