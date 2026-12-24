#pragma once
// MTBStudioX Pro original fighting preview move set.
// The preview used to register a single one-button jab per fighter, so the
// command buffer's motion matching (fixed at 7e29ffa) was never reachable on
// screen. This adds a quarter-circle special, read relative to the way each
// fighter faces: "forward" is towards the opponent on either side.
#include "fighting_match_runtime.hpp"
#include "scene2d.hpp"
#include <array>
#include <cmath>
namespace mtb::fighting {
namespace preview_buttons {
constexpr std::uint64_t up=0x1,down=0x2,back=0x4,forward=0x8,attack=0x1000;
}
constexpr std::uint64_t preview_jab_id=1;
constexpr std::uint64_t preview_special_id=2;
constexpr unsigned preview_special_damage=180;

// Which way each fighter faces. A fighter faces the other one; when their
// centres are level (or a position is not finite) the last facing stays, so
// standing exactly inside each other never flips the controls every frame.
class PreviewFacing {
 std::array<bool,2> left_{{false,true}};
public:
 void reset(){left_={{false,true}};}
 void update(const std::array<mtb::scene2d::Bounds,2>& p){
  const double a=p[0].x+p[0].width*.5,b=p[1].x+p[1].width*.5;
  if(!std::isfinite(a)||!std::isfinite(b)||a==b)return;
  left_[0]=a>b;left_[1]=b>a;
 }
 bool faces_left(unsigned team)const{return team>=1&&team<=2&&left_[team-1];}
};

// The pad as the fighter sees it: when facing left, left and right swap on
// the d-pad and the stick, so commands written for a right-facing fighter
// (forward = 0x8 = right) work on both sides. Everything else is unchanged;
// a NaN stick stays NaN (fighting_buttons ignores it).
inline mtb::input::GamepadState facing_relative(mtb::input::GamepadState s,bool facing_left){
 if(!facing_left)return s;
 const std::uint32_t l=static_cast<std::uint32_t>(preview_buttons::back),r=static_cast<std::uint32_t>(preview_buttons::forward);
 const std::uint32_t had_l=s.buttons&l,had_r=s.buttons&r;
 s.buttons&=~(l|r);
 if(had_l)s.buttons|=r;
 if(had_r)s.buttons|=l;
 s.lx=-s.lx;
 return s;
}

// Down, down-forward, then forward with attack (attack may come a few frames
// after forward while forward is held). Each step forbids the direction that
// would let its run swallow the step before it.
inline InputCommand preview_special_command(){
 using namespace preview_buttons;
 InputCommand c;
 c.steps.push_back({down,forward|back,1,0,false});
 c.steps.push_back({down|forward,back,1,0,false});
 c.steps.push_back({forward|attack,down|back,1,0,false});
 c.max_age=30;c.max_gap=8;
 return c;
}

inline InputCommand preview_jab_command(){
 InputCommand c;c.steps.push_back({preview_buttons::attack,0,1,0,false});return c;
}

// Registers the jab (id 1, 100 damage from the caller) and the special
// (id 2, higher priority, longer and stronger) for one team.
inline bool add_preview_moves(MatchRuntime& match,unsigned team){
 bool ok=match.add_command(team,{preview_jab_id,1,preview_jab_command()});
 ok=match.add_move(team,{preview_jab_id,20,3,8})&&ok;
 ok=match.add_command(team,{preview_special_id,2,preview_special_command()})&&ok;
 ok=match.add_move(team,{preview_special_id,40,8,20,preview_special_damage})&&ok;
 return ok;
}
}
