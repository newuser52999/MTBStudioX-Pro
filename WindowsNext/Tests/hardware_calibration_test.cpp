#include "../Source/Core/hardware_calibration.hpp"
int main(){
 mtb::input::AxisCalibration c{0,2000,4095,0.1,false};double v=0;
 if(!c.apply(4095,v)||v!=1)return 1;
 if(!c.apply(0,v)||v!=-1)return 2;
 if(!c.apply(2050,v)||v!=0)return 3;
 c.inverted=true;if(!c.apply(4095,v)||v!=-1)return 4;
 c.center=0;if(c.apply(100,v)||v!=-1)return 5;
 return 0;
}
