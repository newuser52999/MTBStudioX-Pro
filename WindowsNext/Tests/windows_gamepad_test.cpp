#include "../Source/Core/windows_gamepad.hpp"
int main(){
#ifdef _WIN32
 mtb::input::XInputDevices devices;
 if(devices.read(4).connected)return 1;
 auto states=devices.read_all();
 for(const auto& s:states){if(s.connected&&(s.lx< -1||s.lx>1||s.lt<0||s.lt>1))return 2;}
#endif
 return 0;
}
