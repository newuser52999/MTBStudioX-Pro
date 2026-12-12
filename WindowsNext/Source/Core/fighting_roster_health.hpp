#pragma once
#include "fighting_damage.hpp"
#include "fighting_team_elimination.hpp"
namespace mtb::fighting {
class RosterHealth {
 TeamElimination round_;
 std::array<std::array<Health,6>,2> health_{};
public:
 bool reset(TeamSize size,unsigned hp=1000,bool automatic=true){
 if(!hp||!round_.reset(size,automatic))return false;
 for(auto& team:health_)for(auto& h:team)h={hp,false};
 return true;
 }
 const TeamElimination& round()const{return round_;}
 bool select_next(unsigned team,unsigned slot){return round_.select_next(team,slot);}
 const Health* active_health(unsigned team)const{
 auto slot=round_.active(team);return team>=1&&team<=2&&round_.alive(team,slot)?&health_[team-1][slot]:nullptr;
 }
 bool commit_health(unsigned team,unsigned expected_slot,Health value){
 if(round_.state()!=RoundState::Fighting||team<1||team>2||round_.active(team)!=expected_slot||!round_.alive(team,expected_slot))return false;
 auto& h=health_[team-1][expected_slot];if(value.hp>h.hp)return false;
 h=value;if(!h.hp)return round_.eliminate(team);return true;
 }
};
}
