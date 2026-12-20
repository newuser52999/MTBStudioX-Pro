#include "mtb_fighting_engine.hpp"
#include <memory>
#include <iostream>
using namespace mtb::fighting::advanced;
int main(){
 auto world=std::make_unique<World>();
 Id a,b;Fighter f{};
 if(world->create(1,Mode::TwoD,a)!=Result::Ok||world->create(2,Mode::TwoD,b)!=Result::Ok)return 1;
 for(Frame i=1;i<=6;++i){
  if(world->submit(b,i,{0,0,BtnParry})!=Result::Ok||world->tick()!=Result::Ok||
     !world->get(b,f))return 2;
  if(i<=5&&(f.state!=State::Parry||f.stateTimer!=6-i))return 3;
  if(i==1&&(world->damage(a,b,40)!=Result::Ok||!world->get(b,f)||f.health!=10000||
      world->events().back().type!=EventType::Parried))return 4;
 }
 if(f.state==State::Parry||f.stateTimer){std::cerr<<"FAIL: held parry reopened at frame 6\n";return 5;}
 auto expired=std::make_unique<World>(*world);
 if(expired->damage(a,b,40)!=Result::Ok||!expired->get(b,f)||f.health>=10000)return 6;
 if(world->submit(b,7,{})!=Result::Ok||world->tick()!=Result::Ok||
    world->submit(b,8,{0,0,BtnParry})!=Result::Ok||world->tick()!=Result::Ok||
    !world->get(b,f)||f.state!=State::Parry||f.stateTimer!=5)return 7;
 return 0;
}
