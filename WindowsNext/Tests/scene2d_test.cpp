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
 // At large origins a positive extent may have no representable span.
 // Keep storage validity, but never treat the collapsed interval as solid.
 const double origin=0x1p53;
 const Bounds enclosing{origin-4,origin-4,12,12};
 const Bounds collapsed_x{origin,origin,0.5,4};
 const Bounds collapsed_y{origin,origin,4,0.5};
 if(!collapsed_x.valid()||!collapsed_y.valid())return 12;
 if(enclosing.intersects(collapsed_x)||collapsed_x.intersects(enclosing))return 13;
 if(enclosing.intersects(collapsed_y)||collapsed_y.intersects(enclosing))return 14;
 const double step=std::nextafter(origin,std::numeric_limits<double>::infinity())-origin;
 if(!enclosing.intersects({origin,origin,step,step}))return 15;
 Scene extreme;
 if(!extreme.add({1,enclosing})||!extreme.add({2,collapsed_x})||
    !extreme.add({3,collapsed_y})||!extreme.add({4,{origin,origin,step,step}}))return 16;
 if(extreme.overlaps(1)!=std::vector<std::uint64_t>{4}||
    !extreme.overlaps(2).empty()||!extreme.overlaps(3).empty()||
    extreme.overlaps(4)!=std::vector<std::uint64_t>{1})return 17;
 // Exhaustive small integer grid oracle: count common unit cells, independently
 // of endpoint comparisons. Include empty rectangles and edge contacts.
 for(int ax=-2;ax<=2;++ax)for(int ay=-2;ay<=2;++ay)
 for(int aw=0;aw<=3;++aw)for(int ah=0;ah<=3;++ah)
 for(int bx=-2;bx<=2;++bx)for(int by=-2;by<=2;++by)
 for(int bw=0;bw<=3;++bw)for(int bh=0;bh<=3;++bh){
  const Bounds a{double(ax),double(ay),double(aw),double(ah)};
  const Bounds b{double(bx),double(by),double(bw),double(bh)};
  bool expected=false;
  for(int i=ax;i<ax+aw;++i)for(int j=ay;j<ay+ah;++j)
   if(i>=bx&&i<bx+bw&&j>=by&&j<by+bh)expected=true;
  if(a.intersects(b)!=expected)return 18;
 }
 return 0;
}
