#pragma once
// Original MTBStudioX Pro fighting team-elimination rules.
// No Ikemen GO, OpenMK, or third-party game content incorporated.
#include <array>
#include <cstddef>

namespace mtb::fighting {
enum class TeamSize : unsigned { Solo=1, Trio=3, Six=6 };
enum class RoundState { Ready, Fighting, TeamOneWins, TeamTwoWins };
class TeamElimination {
 static constexpr std::size_t capacity=6;
 std::array<bool,capacity> one_{},two_{};
 unsigned count_=1,active_one_=0,active_two_=0;
 bool auto_advance_=true;
 RoundState state_=RoundState::Ready;
 static unsigned next_alive(const std::array<bool,capacity>& team,unsigned count,unsigned previous){
  for(unsigned k=previous+1;k<count;++k)if(team[k])return k;
  for(unsigned k=0;k<previous&&k<count;++k)if(team[k])return k;
  return count;
 }
public:
 bool reset(TeamSize team_size,bool auto_advance=true){
  unsigned count=static_cast<unsigned>(team_size);
  if(count!=1&&count!=3&&count!=6)return false;
  count_=count;one_.fill(false);two_.fill(false);
  for(unsigned k=0;k<count_;++k){one_[k]=true;two_[k]=true;}
  active_one_=0;active_two_=0;auto_advance_=auto_advance;state_=RoundState::Fighting;
  return true;
 }
 unsigned team_size()const{return count_;}
 unsigned active(unsigned team)const{return team==1?active_one_:team==2?active_two_:count_;}
 bool alive(unsigned team,unsigned slot)const{
  return slot<count_&&(team==1?one_[slot]:team==2?two_[slot]:false);
 }
 RoundState state()const{return state_;}
 bool auto_advance()const{return auto_advance_;}
 bool select_next(unsigned team,unsigned slot){
  if(state_!=RoundState::Fighting||team<1||team>2||slot>=count_||!alive(team,slot))return false;
  unsigned& active_slot=team==1?active_one_:active_two_;
  const auto& roster=team==1?one_:two_;
  if(auto_advance_||(active_slot<count_&&roster[active_slot]))return false;
  active_slot=slot;
  return true;
 }
 bool eliminate(unsigned team){
  if(state_!=RoundState::Fighting||team<1||team>2)return false;
  auto& roster=team==1?one_:two_;
  unsigned& current=team==1?active_one_:active_two_;
  if(current>=count_||!roster[current])return false;
  roster[current]=false;
  const unsigned next=next_alive(roster,count_,current);
  current=next;
  if(next==count_)state_=team==1?RoundState::TeamTwoWins:RoundState::TeamOneWins;
  else if(!auto_advance_)current=count_;
  return true;
 }
};
}
