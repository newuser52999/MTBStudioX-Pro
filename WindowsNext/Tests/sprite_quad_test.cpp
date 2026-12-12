#include "../Source/Core/sprite_quad.hpp"
int main(){
 using namespace mtb::sprites;
 RenderSprite s{{1,{0,0,100,50},{0,0,16,16,100,0}},7,0,0,1,1};
 auto q=build_quads({s},100,100);
 if(q.size()!=1||q[0].texture_id!=7||q[0].vertices[0].x!=-1||q[0].vertices[0].y!=1||q[0].vertices[2].x!=1||q[0].vertices[2].y!=0)return 1;
 if(!build_quads({s},0,100).empty())return 2;
 s.u1=2;if(!build_quads({s},100,100).empty())return 3;
 return 0;
}
