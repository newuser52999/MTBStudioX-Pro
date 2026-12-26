#include "../Source/Core/parallax_camera.hpp"
#include <limits>
int main(){
 mtb::parallax::Camera c;
 if(!c.pan(10,-5)||c.x!=10||c.y!=-5)return 1;
 if(!c.set_zoom(2)||c.zoom!=2)return 2;
 if(!c.zoom_at(4,20,20)||c.zoom!=4||c.x!=0||c.y!=-30)return 3;
 if(c.set_zoom(0)||c.set_zoom(9)||c.pan(std::numeric_limits<double>::infinity(),0))return 4;
 c.reset();if(c.x!=0||c.y!=0||c.zoom!=1)return 5;
 // Identity zoom must not alter camera position for any finite anchor.
 const auto huge=(std::numeric_limits<double>::max)();
 c={1,-2,1};
 if(!c.zoom_at(1,huge,-huge)||c.x!=1||c.y!=-2||c.zoom!=1)return 6;
 c={huge,-huge,2};
 if(!c.zoom_at(2,-huge,huge)||c.x!=huge||c.y!=-huge||c.zoom!=2)return 7;
 c={std::numeric_limits<double>::quiet_NaN(),0,1};
 if(c.zoom_at(1,0,0))return 8;
 return 0;
}
