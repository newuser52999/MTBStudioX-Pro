#include "../Source/Core/cpu_upscale.hpp"
int main(){std::vector<std::uint8_t> a={0,0,0,255,200,200,200,255},b;if(!mtb::upscale::resize_rgba(a,2,1,3,1,b)||b.size()!=12||b[4]!=100||b[7]!=255)return 1;auto old=b;if(mtb::upscale::resize_rgba(a,0,1,3,1,b)||b!=old)return 2;return 0;}
