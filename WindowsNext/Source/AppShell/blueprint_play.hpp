#pragma once
// Connects the project's Blueprints to a running stage::StagePlay and to the
// project's timeline. Used by the native play window and the editor's play test.
#include "blueprint_project_runtime.hpp"
#include "../Core/stage_play.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb::app::blueprint_play {

inline blueprint_native::GameState read(const stage::StagePlay& game){
 blueprint_native::GameState s;
 const auto& p=game.player();
 s.x=std::llround(p.x);s.y=std::llround(p.y);
 s.health=std::llround(game.health().current());
 s.coins=game.coins();s.falls=game.deaths();
 s.key=game.has_key();s.grounded=p.grounded;
 return s;
}
// Works for anything with Core's media_timeline() and dialogue().
template<class Session>
blueprint_native::MovieInfo read_movie(const Session& session){
 blueprint_native::MovieInfo m;
 std::uint64_t end=0;
 for(const auto& clip:session.media_timeline().clips())end=(std::max)(end,clip.end_ms());
 for(const auto& cue:session.dialogue().cues())end=(std::max)(end,cue.end_ms);
 m.clips=static_cast<std::int64_t>(session.media_timeline().clips().size());
 m.lines=static_cast<std::int64_t>(session.dialogue().size());
 m.length_ms=static_cast<std::int64_t>(end);
 return m;
}

// Adds the graphs' commands to the player's own input. A key the player holds
// wins over Player Move. StagePlay jumps when the button goes down, so a graph
// that asks every frame gets the button pressed and released in turn.
class Driver {
 bool pressed_=false;
public:
 void reset(){pressed_=false;}
 stage::PlayInput apply(stage::PlayInput input,const blueprint_runtime::Commands& c){
  if(c.moves&&input.move==0)input.move=c.move;
  pressed_=c.jump&&!pressed_;
  if(pressed_)input.jump=true;
  return input;
 }
};

} // namespace mtb::app::blueprint_play
