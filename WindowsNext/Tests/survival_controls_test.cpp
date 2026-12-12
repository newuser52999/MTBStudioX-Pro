#include "../Source/Core/survival_controls.hpp"
#include <cmath>
#include <limits>
using namespace mtb::survival;
static bool near(double a,double b){return std::abs(a-b)<0.00001;}
int main(){
 ControlPolicy c;ControlOutput o;
 if(c.style()!=ControlStyle::ClassicTank)return 1;
 if(!c.set_deadzone(0.1)||c.set_deadzone(1)||c.set_deadzone(-0.1))return 2;
 if(c.set_speeds(4,2)||!c.set_speeds(1.5,3.5))return 3;
 if(!c.translate({0,1,0,0,false,false,false,false},90,0,o))return 4;
 if(!near(o.move_x,1)||!near(o.move_y,0)||!near(o.speed,3.5)||!near(o.turn,0))return 5;
 if(!c.translate({1,0,0,0,false,false,false,false},0,0,o)||!near(o.turn,1)||!near(o.speed,0))return 6;
 if(!c.select(ControlStyle::Modern)||!c.translate({0,1,0,0,false,false,false,false},0,90,o))return 7;
 if(!near(o.move_x,1)||!near(o.move_y,0)||!near(o.turn,0))return 8;
 if(!c.translate({1,0,0,0,true,true,true,true},0,0,o)||!near(o.move_x,1)||!near(o.move_y,0)||!near(o.speed,1.5)||!o.aim||!o.shoot||o.attack)return 9;
 if(!c.translate({0,0,0.5,-0.5,false,false,true,true},0,0,o)||o.shoot||!o.attack||!near(o.look_x,0.5))return 10;
 if(!c.translate({0.05,0,0,0,false,false,false,false},0,0,o)||!near(o.move_x,0)||!near(o.speed,0))return 11;
 if(!c.translate({1,1,0,0,false,false,false,false},0,0,o)||o.speed>3.50001)return 12;
 ControlOutput prev=o;
 if(c.translate({std::numeric_limits<double>::quiet_NaN(),1},0,0,o)||!near(o.move_x,prev.move_x))return 13;
 if(c.translate({0,1},0,std::numeric_limits<double>::infinity(),o))return 14;
 if(c.select(static_cast<ControlStyle>(99))||c.style()!=ControlStyle::Modern)return 15;
 if(!c.select(ControlStyle::ClassicTank)||!c.translate({0,-1},0,0,o)||!near(o.move_y,-1))return 16;
 return 0;
}
