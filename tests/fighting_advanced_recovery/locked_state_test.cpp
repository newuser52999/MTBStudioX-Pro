#include "mtb_fighting_engine.hpp"
#include <iostream>
#include <memory>
#include <vector>
using namespace mtb::fighting::advanced;
int main() {
 for(const auto mode:{Mode::TwoD,Mode::TwoPointFiveD,Mode::ThreeD}){
  for(const auto lock:{State::Grappled,State::Knockdown,State::Recovery}){
   for(const Frame lockFrame:{Frame{1},Frame{3}}){
   auto world=std::make_unique<World>(),scratch=std::make_unique<World>(),replay=std::make_unique<World>();
   Id a,b;Fighter f{},target{};
   Move move;move.button=BtnLight;move.startup=2;move.active=3;move.recovery=1;move.damage=100;
   if(world->create(1,mode,a)!=Result::Ok||world->create(2,mode,b)!=Result::Ok||
      world->set_position(b,{2000,0,0})!=Result::Ok||
      world->define_move(a,move)!=Result::Ok||world->submit(a,1,{0,0,BtnLight})!=Result::Ok)return 1;
   for(Frame tick=1;tick<=lockFrame;++tick)if(world->tick_with_workspace(*scratch)!=Result::Ok)return 1;
   if(!world->get(a,f)||f.activeMove==UINT32_MAX||
      world->set_position(b,{0,0,0})!=Result::Ok||
      world->submit(a,lockFrame+1,{1,1,BtnLight})!=Result::Ok||
      world->transition(a,lock,4)!=Result::Ok)return 1;
   if(!world->get(a,f)||f.activeMove!=UINT32_MAX||f.moveFrame||
      world->events().size()<2||world->events().back().type!=EventType::AttackEnded||
      world->events()[world->events().size()-2].type!=EventType::HitboxOff)return 7;
   std::vector<std::uint8_t>snapshot;
   if(world->save(snapshot)!=Result::Ok||replay->load(snapshot)!=Result::Ok)return 2;
   for(int step=1;step<=3;++step){
    if(world->tick_with_workspace(*scratch)!=Result::Ok||replay->tick_with_workspace(*scratch)!=Result::Ok||
       world->checksum()!=replay->checksum()||!world->get(a,f)||!world->get(b,target))return 3;
    if(f.state!=lock||f.stateTimer!=4-step||target.health!=10000){
     std::cerr<<"locked state attack leaked: mode="<<int(mode)<<" lock="<<int(lock)
              <<" step="<<step<<" target health="<<target.health<<'\n';return 4;
    }
   }
   const auto before=world->checksum();
   if(world->transition(a,State::Parry,5)!=Result::Rejected||world->checksum()!=before)return 5;
   if(world->tick_with_workspace(*scratch)!=Result::Ok||!world->get(a,f)||
      f.stateTimer!=0||f.state==lock||
      replay->tick_with_workspace(*scratch)!=Result::Ok||world->checksum()!=replay->checksum())return 6;
   }
  }
 }
 std::cout<<"18 locked-state/plane/startup-active combinations, snapshot replay and expiry passed\n";
}
