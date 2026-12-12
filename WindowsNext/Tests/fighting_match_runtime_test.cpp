#include "../Source/Core/fighting_match_runtime.hpp"
using namespace mtb::fighting;
int main(){
 MatchRuntime m;if(!m.reset(TeamSize::Solo,100))return 1;
 InputCommand c;c.steps.push_back({0x1000,0,1,0,false});
 if(!m.add_command(1,{1,1,c})||!m.add_move(1,{1,3,0,1}))return 2;
 HitboxWorld w;if(!w.add({1,{0,0,10,10},0,true,true},1,HitboxRole::Attack)||!w.add({2,{1,1,10,10},0,true,true},2,HitboxRole::Hurt))return 3;
 mtb::input::GamepadState s{};s.connected=true;s.buttons=0x1000;
 if(!m.tick(1,1,s,w,1,2,100)||m.roster().round().state()!=RoundState::TeamOneWins)return 4;
 if(!m.reset(TeamSize::Trio,100,false))return 5;
 if(!m.tick(1,1,s,w,1,2,100)||m.roster().active_health(2))return 6;
 if(!m.select_next(2,2)||!m.roster().active_health(2)||m.roster().active_health(2)->hp!=100)return 7;
 if(!m.reset(TeamSize::Solo,100)||!m.tick(1,1,s,w,1,2,100)||m.roster().round().state()!=RoundState::TeamOneWins)return 8;
 return 0;
}
