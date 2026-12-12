#include "glb.hpp"
#include <cassert>
using namespace mtb::geometry;
int main(){std::vector<unsigned char> b={0x67,0x6c,0x54,0x46,2,0,0,0,24,0,0,0,4,0,0,0,0x4a,0x53,0x4f,0x4e,123,125,32,32};assert(glb_container_valid(b));assert(!glb_container_valid(b,23));auto c=b;c[0]=0;assert(!glb_container_valid(c));c=b;c[4]=1;assert(!glb_container_valid(c));c=b;c[12]=8;assert(!glb_container_valid(c));c=b;c[16]=0;assert(!glb_container_valid(c));b.pop_back();assert(!glb_container_valid(b));}
