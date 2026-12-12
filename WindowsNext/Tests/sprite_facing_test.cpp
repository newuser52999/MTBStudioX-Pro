#include "../Source/Core/sprite_facing.hpp"
#include <limits>
int main(){using namespace mtb::sprites;unsigned f=99;
 if(!facing_from_direction(1,0,8,f)||f!=0)return 1;
 if(!facing_from_direction(0,1,8,f)||f!=2)return 2;
 if(!facing_from_direction(-1,0,8,f)||f!=4)return 3;
 if(!facing_from_direction(0,-1,8,f)||f!=6)return 4;
 if(!facing_from_direction(0,1,4,f)||f!=1)return 5;
 if(facing_from_direction(0,0,8,f)||f!=1||facing_from_direction(1,0,5,f)||facing_from_direction(std::numeric_limits<double>::infinity(),0,8,f))return 6;
 Atlas a{16,16,4,{{0,0,16,16,100,0}}};if(!atlas_supports_facing(a,0)||atlas_supports_facing(a,4))return 7;
 return 0;}
