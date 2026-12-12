#include "../Source/Core/sprite_scene.hpp"
int main(){
 mtb::scene2d::Scene s;
 s.add({1,{0,0,10,10},0.8,true,true});
 s.add({2,{4,5,10,10},0.2,true,true});
 s.add({3,{0,0,10,10},0.1,false,true});
 mtb::sprites::Atlas a{64,32,1,{{0,0,32,32,100,0},{32,0,32,32,100,0}}};
 auto list=mtb::sprites::build_draw_list(s,a,0,100);
 if(list.size()!=2||list[0].id!=2||list[1].id!=1||list[0].frame.x!=32||list[0].bounds.x!=4)return 1;
 if(!mtb::sprites::build_draw_list(s,a,1,0).empty())return 2;
 a.width=0;
 if(!mtb::sprites::build_draw_list(s,a,0,0).empty())return 3;
 return 0;
}
