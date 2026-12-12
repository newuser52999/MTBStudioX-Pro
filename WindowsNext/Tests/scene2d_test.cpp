#include "../Source/Core/scene2d.hpp"
#include <limits>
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
 return 0;
}
