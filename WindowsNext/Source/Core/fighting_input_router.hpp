#pragma once
// Original MTBStudioX Pro adapter: isolated command history for each team member.
#include "fighting_input_buffer.hpp"
#include "fighting_team_elimination.hpp"
#include <array>
#include <cstdint>
namespace mtb::fighting {
class FighterInputRouter {
 std::array<std::array<InputBuffer,6>,2> buffers_{};
 static bool active_slot(const TeamElimination& round,unsigned team,unsigned& slot){
  if(round.state()!=RoundState::Fighting||team<1||team>2)return false;
  slot=round.active(team);
  return slot<round.team_size()&&round.alive(team,slot);
 }
public:
 void clear(){for(auto& team:buffers_)for(auto& fighter:team)fighter.clear();}
 bool record(const TeamElimination& round,unsigned team,std::uint64_t frame,std::uint64_t buttons){
  unsigned slot=0;
  return active_slot(round,team,slot)&&buffers_[team-1][slot].push(frame,buttons);
 }
 bool command_ready(const TeamElimination& round,unsigned team,const InputCommand& command)const{
  unsigned slot=0;
  return active_slot(round,team,slot)&&buffers_[team-1][slot].matches(command);
 }
 std::size_t buffered_frames(const TeamElimination& round,unsigned team)const{
  unsigned slot=0;
  return active_slot(round,team,slot)?buffers_[team-1][slot].size():0;
 }
};
}
