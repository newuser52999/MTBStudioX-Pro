#include "../Source/Core/fighting_gamepad.hpp"
int main(){
 mtb::input::GamepadState s{};s.connected=true;s.lx=-1;s.ly=1;s.rt=1;s.buttons=0x1000;
 if(mtb::fighting::fighting_buttons(s)!=(0x1005ull|(1ull<<33)))return 1;
 s.connected=false;if(mtb::fighting::fighting_buttons(s))return 2;
 return 0;
}
