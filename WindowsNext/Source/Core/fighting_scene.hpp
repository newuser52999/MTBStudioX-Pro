#pragma once
#include "fighting_roster_assets.hpp"
#include "scene2d.hpp"
namespace mtb::fighting {
struct FighterScene {
 mtb::scene2d::Scene scene;
 std::array<std::uint64_t,2> assets{};
 bool rebuild(const RosterAssets& roster,const TeamElimination& round,const std::array<mtb::scene2d::Bounds,2>& positions){
 FighterScene next;
 for(unsigned i=0;i<2;++i){
 if(!positions[i].valid())return false;
 next.assets[i]=roster.active_asset(round,i+1);
 if(next.assets[i]&&!next.scene.add({i+1,positions[i],0.5,true,true}))return false;
 }
 *this=std::move(next);return true;
 }
};
}
