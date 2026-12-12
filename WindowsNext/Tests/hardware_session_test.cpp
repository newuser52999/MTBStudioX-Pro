#include "../Source/Core/hardware_session.hpp"
using namespace mtb::input;
int main(){
 HardwareBridge b;b.enable(true);b.assign(0,42);
 HardwareSession s;if(!s.configure(42,HardwareTransport::USB_HID,100))return 1;
 std::array<AxisCalibration,4> c;for(auto& a:c)a={0,2048,4095,0,false};
 std::vector<std::uint8_t> bytes(14);bytes[10]=1;
 if(!s.receive(b,bytes,c,100)||!s.connected()||!b.read(0).connected)return 2;
 if(s.expire(b,199)||!s.expire(b,200)||b.read(0).connected||s.connected())return 3;
 if(!s.receive(b,bytes,c,201))return 4;
 s.disconnect(b);if(b.read(0).buttons||s.connected())return 5;
 return 0;
}
