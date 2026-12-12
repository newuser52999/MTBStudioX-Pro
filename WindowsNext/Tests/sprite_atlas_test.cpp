#include "../Source/Core/sprite_atlas.hpp"
int main(){
 using namespace mtb::sprites;
 Atlas a{256,128,4,{{0,0,32,32,100,0},{32,0,32,32,200,0},{64,0,32,32,100,1},{96,0,32,32,100,2},{128,0,32,32,100,3}}};
 if(!a.valid())return 1;
 if(a.frame_for(0,0)!=0||a.frame_for(0,99)!=0||a.frame_for(0,100)!=1)return 2;
 if(a.frame_for(0,300)!=0||a.frame_for(1,0)!=2||a.frame_for(3,150)!=4)return 3;
 if(a.frame_for(4,0)!=a.frames.size())return 4;
 Atlas bad=a;bad.frames[0].x=250;if(bad.valid())return 5;
 bad=a;bad.frames[0].duration_ms=0;if(bad.valid())return 6;
 bad=a;bad.facings=5;if(bad.valid())return 7;
 bad=a;bad.frames[0].facing=4;if(bad.valid())return 8;
 bad=a;bad.width=0;if(bad.valid())return 9;
 Atlas grid; if(!grid_atlas(64,32,4,2,80,grid)||grid.frames.size()!=8||grid.frames[5].x!=16||grid.frames[5].y!=16||grid.frame_for(0,400)!=5)return 20;
 if(grid_atlas(63,32,4,2,80,grid)||grid.frames.size()!=8)return 21;
 if(!directional_grid_atlas(64,64,4,8,80,8,grid)||grid.facings!=8||grid.frame_for(7,80)!=29||grid.frame_for(7,320)!=28)return 22;
 if(directional_grid_atlas(64,64,4,2,80,4,grid)||grid.facings!=8)return 23;
 if(!directional_grid_atlas(64,64,4,8,80,4,grid)||grid.frame_for(3,0)!=24)return 24;
 return 0;
}
