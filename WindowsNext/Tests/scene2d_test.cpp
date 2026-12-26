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
 // Runtime solvers place bodies at rounded endpoints. Exact residuals must
 // not turn a resolved contact into an overlap, on either axis or direction.
 const Bounds a{0.1,0,0.4,1},b{0.5,0,1,1};
 const Bounds c{0,0.1,1,0.4},d{0,0.5,1,1};
 if(a.intersects(b)||b.intersects(a)||c.intersects(d)||d.intersects(c))return 12;
 const double below=std::nextafter(0.5,0.0),above=std::nextafter(0.5,1.0);
 if(!a.intersects({below,0,1,1})||a.intersects({above,0,1,1}))return 13;
 // A positive extent can collapse in the rounded coordinate representation.
 // Preserve the runtime contract; an exact predicate needs coordinated solvers.
 const double base=std::ldexp(1.0,53);
 const Bounds tiny{base,base,1,1};
 if(tiny.intersects(tiny))return 14;
 return 0;
}
