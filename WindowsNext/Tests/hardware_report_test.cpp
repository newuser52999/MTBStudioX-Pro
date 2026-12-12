#include "../Source/Core/hardware_report.hpp"
using namespace mtb::input;
int main(){
 std::array<AxisCalibration,4> c;for(auto& a:c)a={0,2048,4095,0,false};
 std::vector<std::uint8_t> bytes{255,15,0,8,0,0,0,8,255,0,1,0,0,128};
 HardwareBridge b;b.enable(true);b.assign(0,42);
 if(!submit_custom_report(b,HardwareTransport::USB_HID,42,bytes,c))return 1;
 auto s=b.read(0);if(s.lx!=1||s.ly!=0||s.rx!=-1||s.lt!=1||s.buttons!=0x80000001u)return 2;
 bytes.pop_back();if(submit_custom_report(b,HardwareTransport::USB_HID,42,bytes,c))return 3;
 return 0;
}
