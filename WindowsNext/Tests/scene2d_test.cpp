#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <limits>
// Emulate the Windows RPC header's small macro even on non-Windows CI.
#pragma push_macro("small")
#undef small
#define small char
#include "../Source/Core/scene2d.hpp"
static_assert(sizeof(small)==sizeof(char), "scene2d must preserve the RPC macro");
#pragma pop_macro("small")
int main(){
 using namespace mtb::scene2d;
 Scene s;
 if(!s.add({5,{0,0,10,10},0.8,true,true}))return 1;
 if(!s.add({3,{2,2,4,4},0.2,true,true}))return 2;
 if(!s.add({7,{11,1,2,2},0.1,false,true}))return 3;
 if(!s.add({9,{0,0,10,10},0.9,true,false}))return 4;
 if(s.add({3,{1,1,1,1},0.2,true,true})||s.add({0,{1,1,1,1},0.2,true,true}))return 5;
 if(s.add({10,{0,0,-1,1},0.2,true,true})||s.add({11,{0,0,1,1},1.1,true,true}))return 6;
 auto order=s.draw_order();
 if(order.size()!=3||order[0]!=3||order[1]!=5||order[2]!=9)return 7;
 auto hits=s.overlaps(5);
 if(hits.size()!=1||hits[0]!=3)return 8;
 if(!s.remove(3)||s.remove(3)||s.size()!=3||!s.overlaps(5).empty())return 9;
 Bounds boundary{0,0,2,2};
 if(boundary.intersects({2,0,3,3})||!boundary.intersects({1,1,2,2}))return 10;
 if(s.add({99,{0,0,std::numeric_limits<double>::quiet_NaN(),4},0.4,true,true}))return 11;
 // Check exact open-edge overlap when endpoints round to the same double.
 const double base=std::ldexp(1.0,53);
 const Bounds tiny{base,base,1,1};
 if(!tiny.intersects(tiny))return 12;
 const Bounds a{base,0,2.5,1},b{base+2,0,1,1};
 if(!a.intersects(b)||!b.intersects(a))return 13;
 if(Bounds{base,0,2,1}.intersects(b)||Bounds{base,0,1.5,1}.intersects(b))return 14;
 // Independent integer-grid oracle: endpoints are integer quarter-ULPs.
 for(int e=-900;e<=900;e+=15){
  const double start=std::ldexp(1.0,e),quarter=std::ldexp(1.0,e-54);
  for(int i=0;i<=16;i+=8)for(int j=0;j<=16;j+=8)
   for(int w=1;w<=20;++w)for(int v=1;v<=20;++v){
    const Bounds p{start+i*quarter,0,w*quarter,1},q{start+j*quarter,0,v*quarter,1};
    const bool expected=j<i+w&&i<j+v;
    if(p.intersects(q)!=expected||q.intersects(p)!=expected)return 15;
   }
 }
 return 0;
}
