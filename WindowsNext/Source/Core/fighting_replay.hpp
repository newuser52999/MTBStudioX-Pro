#pragma once
// Input replay for fighting_match_step. Interface version: fighting_replay 1.
// Records the resolved pads of every step (after keyboard/controller/CPU
// resolution), the CPU seed and levels, versions, and the state hash after each
// step. Replaying feeds the same pads and compares hashes step by step.
//
// Text form (one header line, one line per step):
//   mtb-fight-replay 1 step=1 arena=640 walk=180 dt=0.01 reach=60 damage=100 hp=1000 team=1 seed=<u64> cpu1=<0-3|-1> cpu2=<0-3|-1>
//   <lx1 hex-float> <buttons1 hex> <lx2 hex-float> <buttons2 hex> <hash hex>
#include "fighting_match_step.hpp"
#include <cinttypes>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace mtb::fighting {
inline constexpr unsigned replay_version=1;

struct ReplayStep { std::array<input::GamepadState,2> pads{}; std::uint64_t hash=0; };
struct Replay {
 MatchConfig config;
 std::uint64_t seed=1;
 int cpu[2]{-1,-1};      // -1 = human input was recorded
 std::vector<ReplayStep> steps;
};

// Steps the match once with `pads`, appending the result to the replay.
inline bool record_step(MatchState& m,Replay& r,const std::array<input::GamepadState,2>& pads){
 if(!step_match(m,pads,r.config))return false;
 r.steps.push_back({pads,match_hash(m)});
 return true;
}

// Replays from a fresh match. Returns -1 when every hash matched, otherwise the
// first step index that differed (or could not run).
inline long verify_replay(const Replay& r,MatchState& m,std::vector<std::uint64_t>* hashes=nullptr){
 if(!reset_match(m,r.config))return 0;
 for(std::size_t i=0;i<r.steps.size();++i){
  if(!step_match(m,r.steps[i].pads,r.config))return long(i);
  const auto h=match_hash(m);
  if(hashes)hashes->push_back(h);
  if(h!=r.steps[i].hash)return long(i);
 }
 return -1;
}

inline std::string to_text(const Replay& r){
 std::ostringstream o;
 char line[256];
 std::snprintf(line,sizeof line,"mtb-fight-replay %u step=%u arena=%a walk=%a dt=%a reach=%a damage=%u hp=%u team=%u seed=%" PRIu64 " cpu1=%d cpu2=%d\n",
  replay_version,match_step_version,r.config.arena,r.config.walk,r.config.dt,r.config.reach,r.config.damage,r.config.hp,unsigned(r.config.team),r.seed,r.cpu[0],r.cpu[1]);
 o<<line;
 for(const auto& s:r.steps){
  std::snprintf(line,sizeof line,"%a %" PRIx32 " %a %" PRIx32 " %016" PRIx64 "\n",s.pads[0].lx,s.pads[0].buttons,s.pads[1].lx,s.pads[1].buttons,s.hash);
  o<<line;
 }
 return o.str();
}

// Strict parse; rejects unknown versions, bad numbers and trailing junk.
inline bool from_text(const std::string& text,Replay& out){
 std::istringstream in(text);std::string line;
 if(!std::getline(in,line))return false;
 Replay r;unsigned version=0,step=0,team=0;
 char tail=0;
 if(std::sscanf(line.c_str(),"mtb-fight-replay %u step=%u arena=%la walk=%la dt=%la reach=%la damage=%u hp=%u team=%u seed=%" SCNu64 " cpu1=%d cpu2=%d %c",
   &version,&step,&r.config.arena,&r.config.walk,&r.config.dt,&r.config.reach,&r.config.damage,&r.config.hp,&team,&r.seed,&r.cpu[0],&r.cpu[1],&tail)!=12)return false;
 if(version!=replay_version||step!=match_step_version||(team!=1&&team!=3&&team!=6))return false;
 r.config.team=TeamSize(team);
 while(std::getline(in,line)){
  if(line.empty())continue;
  ReplayStep s;unsigned b0=0,b1=0;unsigned long long h=0;
  if(std::sscanf(line.c_str(),"%la %x %la %x %llx %c",&s.pads[0].lx,&b0,&s.pads[1].lx,&b1,&h,&tail)!=5)return false;
  s.pads[0].buttons=b0;s.pads[1].buttons=b1;s.pads[0].connected=s.pads[1].connected=true;s.hash=h;
  r.steps.push_back(s);
 }
 out=std::move(r);
 return true;
}
}
