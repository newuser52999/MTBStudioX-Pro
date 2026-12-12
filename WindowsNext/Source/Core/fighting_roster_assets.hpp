#pragma once
#include "fighting_team_elimination.hpp"
#include <cstdint>
namespace mtb::fighting {
class RosterAssets {
 std::array<std::array<std::uint64_t,6>,2> assets_{};
public:
 bool assign(unsigned team,unsigned slot,std::uint64_t asset){if(team<1||team>2||slot>=6||!asset)return false;assets_[team-1][slot]=asset;return true;}
 std::uint64_t asset(unsigned team,unsigned slot)const{return team>=1&&team<=2&&slot<6?assets_[team-1][slot]:0;}
 std::uint64_t active_asset(const TeamElimination& round,unsigned team)const{
 auto slot=round.active(team);return round.alive(team,slot)?asset(team,slot):0;
 }
};
}
