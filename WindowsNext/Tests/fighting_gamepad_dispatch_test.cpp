#include "../Source/Core/fighting_gamepad_dispatch.hpp"
using namespace mtb::fighting;
int main(){
 GamepadDispatch d;InputCommand c;c.steps.push_back({0x1000,0,1,0,false});
 if(!d.add(0,{7,1,c}))return 1;
 mtb::input::GamepadState s{};s.connected=true;s.buttons=0x1000;
 std::uint64_t action=0;
 if(!d.tick(0,1,s,action)||action!=7)return 2;
 if(!d.tick(1,1,s,action)||action)return 3;
 if(!d.tick(0,2,s,action)||action)return 4;
 s.connected=false;if(!d.tick(0,3,s,action)||action)return 5;
 s.connected=true;if(!d.tick(0,4,s,action)||action!=7)return 6;
 return 0;
}
