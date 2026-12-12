#include "../Source/Core/fighting_roster_health.hpp"
using namespace mtb::fighting;
int main(){
 RosterHealth r;if(!r.reset(TeamSize::Trio,100))return 1;
 for(unsigned i=0;i<3;++i){if(!r.active_health(1)||r.active_health(1)->hp!=100||!r.commit_health(1,i,{0,false}))return 2;}
 if(r.round().state()!=RoundState::TeamTwoWins)return 3;
 if(!r.reset(TeamSize::Six,100,false)||!r.commit_health(2,0,{0,false})||r.active_health(2)||!r.select_next(2,5))return 4;
 if(r.commit_health(2,0,{0,false})||!r.active_health(2))return 5;
 if(!r.reset(TeamSize::Solo)||!r.commit_health(2,0,{0,false})||r.round().state()!=RoundState::TeamOneWins)return 6;
 return 0;
}
