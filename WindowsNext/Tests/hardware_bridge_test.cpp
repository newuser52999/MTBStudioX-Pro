#include "../Source/Core/hardware_bridge.hpp"
using namespace mtb::input;
int main(){
 HardwareBridge b;if(b.assign(0,1))return 1;
 b.enable(true);if(!b.assign(0,1)||b.assign(1,1)||!b.assign(1,2))return 2;
 HardwareSample s;s.device_id=1;s.state.connected=true;s.state.lx=0.5;
 if(!b.submit(s)||b.read(0).lx!=0.5||b.read(1).connected)return 3;
 s.state.connected=false;if(!b.submit(s)||b.read(0).connected)return 4;
 b.enable(false);if(b.submit(s)||b.read(0).connected)return 5;
 return 0;
}
