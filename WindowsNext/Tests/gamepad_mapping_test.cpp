#include "../Source/Core/gamepad_mapping.hpp"
using namespace mtb::input;
int main(){
 GamepadState s{0.5,1,0.25,-0.5,0.8,0.9,0x2000,true};GamepadProfile p;mtb::survival::ControlInput out;
 if(!map_gamepad(s,p,out)||out.move_x!=0.5||!out.walk||!out.aim||!out.fire)return 1;
 p.invert_y=true;if(!map_gamepad(s,p,out)||out.look_y!=0.5)return 2;
 s.connected=false;if(map_gamepad(s,p,out)||out.fire||out.move_x)return 3;
 return 0;
}
