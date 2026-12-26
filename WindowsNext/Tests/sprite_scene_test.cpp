#include "../Source/Core/sprite_scene.hpp"
#include <limits>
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
 // Restored paused timestamps can be finite but outside uint64_t range.
 const auto huge=(std::numeric_limits<double>::max)();
 if(!playback.restore({huge,1,false,false})||
    !mtb::sprites::advance_binding(bindings[0],playback,0)||bindings[0].time_ms!=199||
    playback.time_ms()!=huge||playback.playing())return 9;
 if(!playback.restore({18446744073709551616.0,1,false,true})||
    !mtb::sprites::advance_binding(bindings[0],playback,0)||bindings[0].time_ms!=199)return 10;
 if(!playback.restore({199.75,1,false,false})||
    !mtb::sprites::advance_binding(bindings[0],playback,0)||bindings[0].time_ms!=199)return 11;
 // Maximum valid cycle stays exactly representable and clamps at its end.
 const auto max_frame=(std::numeric_limits<std::uint32_t>::max)();
 mtb::sprites::Atlas long_atlas{1,1,1,std::vector<mtb::sprites::Frame>(16384,{0,0,1,1,max_frame,0})};
 const std::uint64_t long_cycle=std::uint64_t(max_frame)*16384;
 mtb::sprites::SpriteBinding long_binding{1,&long_atlas,0,0};
 if(!playback.restore({static_cast<double>(long_cycle),1,false,false})||
    !mtb::sprites::advance_binding(long_binding,playback,0)||long_binding.time_ms!=long_cycle-1)return 12;
 if(!playback.restore({static_cast<double>(long_cycle)-1.5,1,false,false})||
    !mtb::sprites::advance_binding(long_binding,playback,0)||long_binding.time_ms!=long_cycle-2)return 13;
 a.width=0;
 if(!mtb::sprites::build_draw_list(s,a,0,0).empty())return 3;
 return 0;
}
