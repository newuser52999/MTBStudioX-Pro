#include "../Source/AppShell/alpine_renderer.hpp"
#include <iostream>
int main(){
    using namespace mtb;
    const auto episode=lab::Episode(lab::Task::Racing,lab::demo_seed);
    preview::Race race(episode.race);
    const auto model=lab::bundled(lab::Task::Racing);
    const alpine::Sky sky{2,2,{0x8ab1df,0x916ea7,0xc0d8fc,0xeba17c}};
    alpine::Renderer renderer;
    auto first=renderer.render(race,sky,640,360);
    if(first.size()!=640*360||first!=renderer.render(race,sky,640,360))return 1;
    if(first==renderer.render(race,{},640,360))return 2;
    const auto before=race.cars[0].body.x;
    for(int tick=1;tick<=320;++tick)race.tick(tick,model,{0,1,0});
    const auto position=race.cars[0].body.x;
    if(position<=before || first==renderer.render(race,sky,640,360))return 3;
    if(renderer.render(race,sky,3840,2160).size()!=8294400 || race.cars[0].body.x!=position)return 4;
    try{renderer.render(race,sky,8192,4320);return 5;}catch(const std::invalid_argument&){}
    std::cout<<"Chase camera determinism, fallback, 4K dimensions and physics isolation passed\n";
}
