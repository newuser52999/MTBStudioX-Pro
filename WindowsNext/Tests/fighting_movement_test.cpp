#include "../Source/Core/fighting_movement.hpp"
int main(){std::array<mtb::scene2d::Bounds,2> p{{{0,0,10,20},{50,0,10,20}}};std::array<mtb::input::GamepadState,2> s{};s[0].connected=true;s[0].lx=1;if(!mtb::fighting::move_fighters(p,s,100,100,.1)||p[0].x!=10)return 1;
 // Walking into the other fighter stops at contact instead of refusing the whole step.
 if(!mtb::fighting::move_fighters(p,s,100,200,.2)||p[0].x!=40||p[1].x!=50)return 2;return 0;}
