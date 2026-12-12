#include "../Source/Core/fighting_team_elimination.hpp"
int main(){
 using namespace mtb::fighting;
 TeamElimination m;
 if(!m.reset(TeamSize::Trio)||m.team_size()!=3||m.active(1)!=0||m.state()!=RoundState::Fighting)return 1;
 if(m.eliminate(3)||m.eliminate(0)||!m.eliminate(1)||m.active(1)!=1)return 2;
 if(!m.eliminate(1)||m.active(1)!=2||!m.eliminate(1)||m.state()!=RoundState::TeamTwoWins)return 3;
 if(m.eliminate(1)||m.select_next(2,0))return 4;
 if(!m.reset(TeamSize::Six,false)||!m.eliminate(2)||m.active(2)!=6)return 5;
 if(m.select_next(2,0)||!m.select_next(2,4)||m.active(2)!=4)return 6;
 if(!m.eliminate(2)||m.active(2)!=6||!m.select_next(2,5))return 7;
 if(!m.reset(TeamSize::Solo)||!m.eliminate(2)||m.state()!=RoundState::TeamOneWins)return 8;
 if(m.reset(static_cast<TeamSize>(9))||m.team_size()!=1)return 9;
 return 0;
}
