#include "../Source/Core/image_budget.hpp"
int main(){
 constexpr auto GiB=1024ull*1024*1024;
 if(mtb::image_bytes(11520,6480)!=298598400ull)return 1;
 if(mtb::image_budget(0,1,1,1,GiB))return 2;
 if(mtb::image_budget(1,1,16385,1,GiB))return 3;
 if(mtb::image_budget(1920,1080,11520,6480,GiB))return 4;
 if(!mtb::image_budget(1920,1080,11520,6480,4*GiB))return 5;
 return 0;
}
