#include "../Source/Core/parallax_rig.hpp"
#include <limits>
int main(){
 using namespace mtb::parallax;
 Rig rig;
 if(!rig.add({1,0,50,20,true})||!rig.add({2,0.5,10,0,true})||!rig.add({3,1,0,0,true}))return 1;
 if(rig.add({1,0.3,0,0,true})||rig.add({4,-0.2,0,0,true}))return 2;
 auto order=rig.draw_order();
 if(order.size()!=3||order[0]!=1||order[1]!=2||order[2]!=3)return 3;
 Position output;
 if(!rig.project(1,{20,10},2,output)||output.x!=100||output.y!=40)return 4;
 if(!rig.project(2,{20,10},2,output)||output.x!=0||output.y!=-10)return 5;
 if(!rig.project(3,{20,10},2,output)||output.x!=-40||output.y!=-20)return 6;
 if(rig.project(3,{0,0},-1,output)||rig.project(3,{0,0},std::numeric_limits<double>::infinity(),output))return 7;
 if(!rig.move(2,30,0)||!rig.project(2,{20,10},2,output)||output.x!=40)return 8;
 if(rig.move(2,std::numeric_limits<double>::quiet_NaN(),0))return 9;
 if(!rig.remove(2)||rig.remove(2)||rig.size()!=2||rig.project(2,{0,0},1,output))return 10;
 return 0;
}
