#pragma once
#include <stdexcept>
#include <iterator>
#include "../WindowsNext/Source/Core/fighting_match_runtime.hpp"
#include "../WindowsNext/Source/Core/fighting_dynamic_hitboxes.hpp"

namespace mtb::martial {
constexpr double dt=1./120;
constexpr unsigned guard=0x2000;
struct Technique {
    unsigned button,duration,begin,end,damage;
    double reach;
    const wchar_t* label;
    unsigned guard_break_damage=0;
};
// Times in fixed ticks. The animation, active hitbox and recovery use the
// same clock. Longer reaches trade speed and recovery for space.
inline constexpr Technique moves[]={
    {0,0,0,0,0,0,L"Ready"},
    {0x1000,24,5,10,100,60,L"Jab"},
    {0x4000,45,16,23,145,78,L"Roundhouse"},
    {0x8000,36,11,17,125,52,L"Uppercut"},
    {0x0100,62,28,35,180,86,L"Spinning heel"},
    {0x0200,40,13,19,120,73,L"Side kick"},
    // The two-palm strike is a risky read. Defenders can retreat, strike or drop guard.
    {0x0080,46,18,23,60,49,L"Palm break",155}
};
constexpr unsigned palm=6;
constexpr unsigned attacks=0xd380;
inline void install(fighting::MatchRuntime& match){
    for(unsigned team=1;team<=2;++team){
        for(unsigned i=1;i<std::size(moves);++i){
            const auto& m=moves[i];
            fighting::InputCommand command;
            command.max_age=1;
            command.steps.push_back({m.button,guard,1,0,false});
            if(!match.add_command(team,{i,int(i),command}) ||
               !match.add_move(team,{i,m.duration,m.begin,m.end,m.damage,m.guard_break_damage}))
                throw std::runtime_error("invalid technique");
        }
    }
}
inline unsigned current(const fighting::MatchRuntime& match,unsigned team){
    const auto id=match.move_id(team);
    return id<std::size(moves)?unsigned(id):0;
}
using Bounds=std::array<scene2d::Bounds,2>;
// One contact per attacker per tick. Capture guard before damage can clear
// it or eliminate a fighter, including on a lethal hit.
struct Impact {unsigned damage=0;bool blocked=false,broken=false;};
using Impacts=std::array<Impact,2>;
inline Impacts step(fighting::MatchRuntime& match,Bounds& positions,std::uint64_t frame,
                 std::array<input::GamepadState,2> pads){
    Impacts hits{};
    for(unsigned i=0;i<2;++i){
        if(pads[i].buttons&guard)pads[i].buttons&=~attacks;
        match.set_guard(i+1,pads[i].connected&&(pads[i].buttons&guard)!=0);
        const auto id=current(match,i+1);
        if(id>1)pads[i].lx*=.15; // Plant the support foot during committed techniques.
    }
    fighting::move_fighters(positions,pads,640,180,dt);
    for(unsigned i=0;i<2 && match.roster().round().state()==fighting::RoundState::Fighting;++i){
        auto id=current(match,i+1);
        // All attacks have startup frames. The input dispatch can safely start
        // a move this tick before its active interval on a subsequent tick.
        const auto& move=moves[id?id:1];
        fighting::HitboxWorld world;
        if(!fighting::build_fighter_hitboxes(positions,move.reach,world))
            throw std::runtime_error("invalid fighter bounds");
        const auto* victim=match.roster().active_health(2-i);
        if(!victim)break;
        const auto before=*victim;
        match.tick(i+1,frame,pads[i],world,i?3:1,i?2:4,move.damage);
        if(before.hp>victim->hp){
            const bool broken=before.blocking&&move.guard_break_damage;
            hits[i]={before.hp-victim->hp,before.blocking&&!broken,broken};
        }
    }
    return hits;
}
}
