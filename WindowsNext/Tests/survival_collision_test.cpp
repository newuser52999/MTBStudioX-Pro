#include "../Source/Core/survival_collision.hpp"
using namespace mtb::survival;
int main(){
 ControlPolicy c;CameraPolicy camera;CharacterPose p;c.select(ControlStyle::Modern);
 std::vector<mtb::scene2d::Bounds> walls{{1,0,0.1,10}};
 if(!advance_with_collision(c,camera,{1,0},0.25,p,0.5,0.5,walls)||std::abs(p.x-0.5)>1e-8)return 1;
 if(!advance_with_collision(c,camera,{1,1},0.25,p,0.5,0.5,walls)||std::abs(p.x-0.5)>1e-8||p.y<=0)return 2;
 if(!advance_with_collision(c,camera,{-1,0},0.25,p,0.5,0.5,walls)||p.x>=0.5)return 3;
 auto old=p;if(advance_with_collision(c,camera,{1,0},0.25,p,0,1,walls)||p.x!=old.x)return 4;
 return 0;
}
