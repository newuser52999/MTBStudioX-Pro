#include "../Source/Core/stage_background.hpp"
int main(){mtb::stage::Background b;
 if(!b.add({{2,1,10,20,true},22,100,50})||!b.add({{1,0,0,0,true},11,200,100})||!b.add({{3,.5,0,0,false},33,100,100}))return 1;
 if(b.add({{1,0,0,0,true},44,100,100})||b.add({{4,0,0,0,true},44,0,100}))return 2;
 auto c=b.commands({5,10},2);if(c.size()!=2||c[0].texture_id!=11||c[1].texture_id!=22||c[1].sprite.bounds.x!=10||c[1].sprite.bounds.y!=20||c[1].sprite.bounds.width!=200)return 3;
 if(!b.commands({0,0},0).empty()||!b.remove(2)||b.commands({0,0},1).size()!=1)return 4;
 return 0;}
