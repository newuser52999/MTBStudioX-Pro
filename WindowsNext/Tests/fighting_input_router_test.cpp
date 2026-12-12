#include "../Source/Core/fighting_input_router.hpp"
using namespace mtb::fighting;
int main(){
 TeamElimination round;FighterInputRouter router;
 if(!round.reset(TeamSize::Trio))return 1;
 InputCommand jab{{{8,0,1,0,true}},10,3};
 if(router.command_ready(round,1,jab)||router.buffered_frames(round,1))return 2;
 if(!router.record(round,1,10,8)||!router.command_ready(round,1,jab))return 3;
 if(router.command_ready(round,2,jab)||router.record(round,3,10,8))return 4;
 if(!router.record(round,2,11,8)||!router.command_ready(round,2,jab))return 5;
 if(!round.eliminate(1)||round.active(1)!=1||router.command_ready(round,1,jab))return 6;
 if(!router.record(round,1,12,8)||!router.command_ready(round,1,jab))return 7;
 router.clear();
 if(router.command_ready(round,1,jab)||router.command_ready(round,2,jab))return 8;
 if(!round.reset(TeamSize::Solo))return 9;
 if(!router.record(round,1,30,8)||!round.eliminate(1))return 10;
 if(router.command_ready(round,1,jab)||router.record(round,1,31,8))return 11;
 if(round.state()!=RoundState::TeamTwoWins)return 12;
 return 0;
}
