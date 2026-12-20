#include "mtb_fighting_engine.hpp"
#include <cstdio>
#include <memory>
using namespace mtb::fighting::advanced;
int main() {
    auto w = std::make_unique<World>(); Id id; Fighter fighter;
    if(w->create(1,Mode::TwoD,id)!=Result::Ok ||
       w->submit(id,1,Input{1,0,0})!=Result::Ok ||
       w->submit(id,2,Input{})!=Result::Ok ||
       w->tick()!=Result::Ok || !w->get(id,fighter)) return 2;
    auto x1=fighter.position.x;
    if(w->tick()!=Result::Ok || !w->get(id,fighter)) return 2;
    std::printf("tick 1: %d mm; tick 2: %d mm\n",x1,fighter.position.x);
    return x1==60 && fighter.position.x==60 ? 0 : 1;
}
