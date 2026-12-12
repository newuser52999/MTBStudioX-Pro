#include "../Source/Core/parallax_camera.hpp"
#include <limits>
int main(){
 mtb::parallax::Camera c;
 if(!c.pan(10,-5)||c.x!=10||c.y!=-5)return 1;
 if(!c.set_zoom(2)||c.zoom!=2)return 2;
 if(!c.zoom_at(4,20,20)||c.zoom!=4||c.x!=0||c.y!=-30)return 3;
 if(c.set_zoom(0)||c.set_zoom(9)||c.pan(std::numeric_limits<double>::infinity(),0))return 4;
 c.reset();if(c.x||c.y||c.zoom!=1)return 5;
 return 0;
}
