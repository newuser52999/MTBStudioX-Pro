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
 mtb::sprites::Atlas b{16,16,1,{{0,0,16,16,50,0}}};
 std::vector<mtb::sprites::SpriteBinding> bindings{{1,&a,0,100},{2,&b,0,0},{3,&a,0,0}};
 auto independent=mtb::sprites::build_draw_list(s,bindings);
 if(independent.size()!=2||independent[0].id!=2||independent[0].frame.width!=16||independent[1].frame.x!=32)return 4;
 bindings[0].atlas=nullptr;
 if(mtb::sprites::build_draw_list(s,bindings).size()!=1)return 5;
 bindings[0].atlas=&a;
 mtb::sprites::Playback playback;
 playback.set_loop(false);playback.play();
 if(!mtb::sprites::advance_binding(bindings[0],playback,250)||bindings[0].time_ms!=199||playback.playing())return 6;
 auto final_frame=mtb::sprites::build_draw_list(s,bindings);
 if(final_frame.size()!=2||final_frame[1].frame.x!=32)return 7;
 playback.stop();
 if(!mtb::sprites::advance_binding(bindings[0],playback,0)||bindings[0].time_ms!=0)return 8;
 a.width=0;
 if(!mtb::sprites::build_draw_list(s,a,0,0).empty())return 3;
 return 0;
}
