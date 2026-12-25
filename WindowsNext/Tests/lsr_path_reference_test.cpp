#include "../Source/Core/lsr_path_reference.hpp"
#include <cmath>
#include <vector>
int main(){
 using namespace mtb::lsr;
 Material emitter;emitter.albedo={0,0,0};emitter.emission={2,3,4};
 std::vector<Sphere> scene{{{0,0,-3},1,emitter}};
 Ray camera{{0,0,0},{0,0,-1}};Hit h;
 if(!nearest_hit(camera,scene,0.0001,100,h)||std::abs(h.t-2)>1e-9)return 1;
 if(nearest_hit({{0,0,0},{0,1,0}},scene,0.0001,100,h))return 2;
 Rng rng(5);auto direct=trace(camera,scene,rng,5);
 if(direct.x!=2||direct.y!=3||direct.z!=4)return 3;
 if(!intersect(camera,scene[0],0.001,100,h)||h.normal.z!=1)return 4;
 std::vector<Sphere> empty;Rng r1(12),r2(12);
 auto a=trace(camera,empty,r1),b=trace(camera,empty,r2);
 if(a.x!=b.x||a.y!=b.y||a.z!=b.z||a.x!=0.03)return 5;
 auto c=pixel(8,8,16,16,scene,1234),d=pixel(8,8,16,16,scene,1234);
 if(c.x!=d.x||c.y!=d.y||c.z!=d.z)return 6;
 auto miss=intersect({{0,0,0},{0,0,0}},scene[0],0,100,h);
 if(miss)return 7;
 const Sphere s{{0,0,0},1,{}};
 if(!intersect({{-2,1,0},{1,0,0}},s,0,10,h)||std::abs(h.t-2)>1e-12)return 8;
 if(!intersect({{0,0,0},{2,0,0}},s,0,10,h)||std::abs(h.t-0.5)>1e-12)return 9;
 if(!intersect({{-3,0,0},{1,0,0}},s,3,10,h)||std::abs(h.t-4)>1e-12)return 10;
 const double nan=std::numeric_limits<double>::quiet_NaN();
 if(intersect({{nan,0,0},{1,0,0}},s,0,10,h))return 11;
 if(intersect({{-3,0,0},{nan,0,0}},s,0,10,h))return 12;
 if(intersect({{-3,0,0},{1,0,0}},s,nan,10,h))return 13;
 if(intersect({{-2,1.0001,0},{1,0,0}},s,0,10,h))return 14;
 return 0;
}
