#pragma once
// Input replay for fighting_match_step and fighting_bout. Interface version:
// fighting_replay 3 (whole bouts, fighter and arena IDs); 1 and 2 are still read.
// Records the resolved pads of every step (after keyboard/controller/CPU
// resolution), the CPU seed and levels, versions, and the state hash after each
// step. Replaying feeds the same pads and compares hashes step by step.
//
// Text form (LF; CR before LF is ignored), one header line then one line a step:
//   mtb-fight-replay 2 step=1 arena=<hexfloat> walk=.. dt=.. reach=.. damage=100 hp=1000 team=1 seed=<u64> cpu1=<0-3|-1> cpu2=<0-3|-1>
//   <lx1 hexfloat> <buttons1 8 hex> <connected1 0|1> <lx2> <buttons2> <connected2> <hash 16 hex>
// Hex floats are written in glibc's shortest spelling on every host.
#include "fighting_bout.hpp"
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace mtb::fighting {
inline constexpr unsigned replay_version=3;

inline constexpr std::size_t max_replay_steps=1u<<20; // ~3 hours at 100 steps a second
struct ReplayStep { std::array<input::GamepadState,2> pads{}; std::uint64_t hash=0; };
struct Replay {
 MatchConfig config;
 std::uint64_t seed=1;
 int cpu[2]{-1,-1};      // -1 = human input was recorded
 // Version 3: a whole bout (rounds, timer, reactions) and what was played.
 bool bout=false;
 BoutRules rules;
 std::string fighter[2]{"explorer","explorer"},arena="dusk"; // [A-Za-z0-9_-]{1,32}
 std::vector<ReplayStep> steps;
};
inline bool valid_replay_id(const std::string& id){
 if(id.empty()||id.size()>32)return false;
 for(char c:id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
 return true;
}

// Steps the match once with `pads`, appending the result to the replay.
inline bool record_step(MatchState& m,Replay& r,const std::array<input::GamepadState,2>& pads){
 // Only what the text form can hold exactly (finite lx within [-1, 1]).
 for(const auto& p:pads)if(!std::isfinite(p.lx)||std::abs(p.lx)>1)return false;
 if(!step_match(m,pads,r.config))return false;
 r.steps.push_back({pads,match_hash(m)});
 return true;
}

// Records one bout step (version 3 replays).
inline bool record_bout_step(BoutState& b,Replay& r,const std::array<input::GamepadState,2>& pads){
 for(const auto& p:pads)if(!std::isfinite(p.lx)||std::abs(p.lx)>1)return false;
 if(!r.bout||r.steps.size()>=max_replay_steps||!step_bout(b,pads,r.config))return false; // stays readable
 r.steps.push_back({pads,bout_hash(b)});
 return true;
}
inline long verify_bout(const Replay& r,BoutState& b,std::vector<std::uint64_t>* hashes=nullptr){
 if(!r.bout||!start_bout(b,r.config,r.rules))return -2;
 for(std::size_t i=0;i<r.steps.size();++i){
  if(!step_bout(b,r.steps[i].pads,r.config))return long(i);
  const auto h=bout_hash(b);
  if(hashes)hashes->push_back(h);
  if(h!=r.steps[i].hash)return long(i);
 }
 return -1;
}

// Replays from a fresh match. Returns -1 when every hash matched, -2 when the
// config cannot start a match, otherwise the first step index that differed
// (or could not run).
inline long verify_replay(const Replay& r,MatchState& m,std::vector<std::uint64_t>* hashes=nullptr){
 if(r.bout){BoutState b;const long v=verify_bout(r,b,hashes);m.stage=b.match.stage;m.positions=b.match.positions;m.frame=b.match.frame;m.steps=b.match.steps;return v;}
 if(!reset_match(m,r.config))return -2;
 for(std::size_t i=0;i<r.steps.size();++i){
  if(!step_match(m,r.steps[i].pads,r.config))return long(i);
  const auto h=match_hash(m);
  if(hashes)hashes->push_back(h);
  if(h!=r.steps[i].hash)return long(i);
 }
 return -1;
}

namespace replay_detail {
// glibc-style shortest hex float ("0x1.4p+9", "-0x1p+0", "0x0p+0"), written by
// hand so every host produces the same bytes (MSVC's %a pads to 13 digits).
inline std::string hexfloat(double v){
 const auto bits=std::bit_cast<std::uint64_t>(v);
 std::string out=(bits>>63)?"-":"";
 const int e=int((bits>>52)&0x7ff);std::uint64_t m=bits&((1ull<<52)-1);
 if(e==0&&m==0)return out+"0x0p+0";
 int exp=e?e-1023:-1022;
 out+=e?"0x1":"0x0";
 if(m){
  char digits[14];int n=0;
  for(int i=12;i>=0;--i)digits[n++]="0123456789abcdef"[(m>>(i*4))&0xf];
  while(n&&digits[n-1]=='0')--n;
  out+='.';out.append(digits,std::size_t(n));
 }
 out+='p';out+=exp<0?'-':'+';out+=std::to_string(exp<0?-exp:exp);
 return out;
}
inline std::string hex(std::uint64_t v,int width){
 std::string s(std::size_t(width),'0');
 for(int i=width-1;i>=0;--i){s[std::size_t(i)]="0123456789abcdef"[v&0xf];v>>=4;}
 return s;
}
inline bool is_hex(const std::string& t,std::size_t max){
 if(t.empty()||t.size()>max)return false;
 for(char c:t)if(!std::isxdigit(static_cast<unsigned char>(c)))return false;
 return true;
}
// Only the writer's own spelling: optional '-', "0x", hex digits, 'p', exponent.
inline bool parse_hexfloat(const std::string& t,double& out){
 const std::size_t at=t[0]=='-'?1:0;
 if(t.size()<at+6||t.compare(at,2,"0x")!=0||t.find('p')==std::string::npos)return false;
 for(std::size_t i=at+2;i<t.size();++i){const char c=t[i];if(!(std::isxdigit(static_cast<unsigned char>(c))||c=='.'||c=='p'||c=='+'||c=='-'))return false;}
 char* end=nullptr;out=std::strtod(t.c_str(),&end);
 // One spelling per value: only what hexfloat() itself writes.
 return end==t.c_str()+t.size()&&std::isfinite(out)&&hexfloat(out)==t;
}
inline bool is_lower_hex(const std::string& t,std::size_t size){
 if(t.size()!=size)return false;
 for(char c:t)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
 return true;
}
inline std::vector<std::string> split(std::string line){
 if(!line.empty()&&line.back()=='\r')line.pop_back(); // CRLF checkouts
 std::vector<std::string> out;std::string cur;
 for(char c:line){if(c==' '){if(cur.empty())return {};out.push_back(cur);cur.clear();}else cur+=c;}
 if(cur.empty())return {}; // trailing space
 out.push_back(cur);
 return out;
}
}


inline std::string to_text(const Replay& r){
 using namespace replay_detail;
 std::string o="mtb-fight-replay "+std::to_string(r.bout?3u:2u)+" step="+std::to_string(match_step_version)+
  " arena="+hexfloat(r.config.arena)+" walk="+hexfloat(r.config.walk)+" dt="+hexfloat(r.config.dt)+" reach="+hexfloat(r.config.reach)+
  " damage="+std::to_string(r.config.damage)+" hp="+std::to_string(r.config.hp)+" team="+std::to_string(unsigned(r.config.team))+
  " seed="+std::to_string(r.seed)+" cpu1="+std::to_string(r.cpu[0])+" cpu2="+std::to_string(r.cpu[1]);
 if(r.bout){
  const auto& b=r.rules;
  o+=" bout="+std::to_string(bout_version)+" seconds="+std::to_string(b.round_seconds)+" need="+std::to_string(b.rounds_to_win)+
     " max="+std::to_string(b.max_rounds)+" intro="+std::to_string(b.intro_steps)+" outro="+std::to_string(b.outro_steps)+
     " stun="+std::to_string(b.hitstun_steps)+" heavy="+std::to_string(b.knockdown_damage)+" down="+std::to_string(b.down_steps)+
     " rise="+std::to_string(b.rise_steps)+" p1="+r.fighter[0]+" p2="+r.fighter[1]+" arena="+r.arena;
 }
 o+="\n";
 for(const auto& s:r.steps){
  for(const auto& p:s.pads)o+=hexfloat(p.lx)+" "+hex(p.buttons,8)+" "+(p.connected?"1":"0")+" ";
  o+=hex(s.hash,16)+"\n";
 }
 return o;
}

// Strict parse of version 2 (and version 1, whose pads were always connected).
// Only the writer's canonical spelling is accepted (lower-case fixed-width hex,
// shortest hex floats, no leading zeros or extra spaces), so one replay has one
// byte form apart from CRLF line ends and a missing final newline. v1 replays
// written by an MSVC build (13-digit %a) are not read. Rejects unknown versions, |lx| > 1, out-of-range
// fields, empty replays and more than max_replay_steps.
inline bool from_text(const std::string& text,Replay& out){
 using namespace replay_detail;
 std::size_t pos=0;
 auto next=[&](std::string& line){if(pos>=text.size())return false;auto end=text.find('\n',pos);if(end==std::string::npos)end=text.size();line=text.substr(pos,end-pos);pos=end+1;return true;};
 std::string line;
 if(!next(line))return false;
 const auto head=split(line);
 if(head.size()<13||head[0]!="mtb-fight-replay")return false;
 auto field=[&](std::size_t i,const char* key,std::string& value){
  const std::string k=std::string(key)+"=";
  if(head[i].compare(0,k.size(),k)!=0)return false;value=head[i].substr(k.size());return !value.empty();
 };
 auto digits=[](const std::string& v,std::uint64_t max,std::uint64_t& n){
  if(v.empty()||v.size()>20)return false;n=0;
  if(v.size()>1&&v[0]=='0')return false; // no leading zeros
  for(char c:v){if(c<'0'||c>'9')return false;const std::uint64_t d=std::uint64_t(c-'0');if(n>(max-d)/10)return false;n=n*10+d;}
  return true;
 };
 Replay r;std::string v;std::uint64_t n=0;
 if(!digits(head[1],9,n)||n<1||n>3)return false;
 const unsigned version=unsigned(n);
 if(head.size()!=(version==3?26u:13u))return false;
 if(!field(2,"step",v)||!digits(v,99,n)||n!=match_step_version)return false;
 if(!field(3,"arena",v)||!parse_hexfloat(v,r.config.arena))return false;
 if(!field(4,"walk",v)||!parse_hexfloat(v,r.config.walk))return false;
 if(!field(5,"dt",v)||!parse_hexfloat(v,r.config.dt))return false;
 if(!field(6,"reach",v)||!parse_hexfloat(v,r.config.reach))return false;
 if(!field(7,"damage",v)||!digits(v,100000,n))return false;r.config.damage=unsigned(n);
 if(!field(8,"hp",v)||!digits(v,1000000,n)||!n)return false;r.config.hp=unsigned(n);
 if(!field(9,"team",v)||!digits(v,6,n)||(n!=1&&n!=3&&n!=6))return false;r.config.team=TeamSize(unsigned(n));
 if(!field(10,"seed",v)||!digits(v,UINT64_MAX,r.seed))return false;
 for(int i=0;i<2;++i){
  if(!field(std::size_t(11+i),i?"cpu2":"cpu1",v))return false;
  if(v=="-1")r.cpu[i]=-1;else if(v.size()==1&&v[0]>='0'&&v[0]<='3')r.cpu[i]=v[0]-'0';else return false;
 }
 if(version==3){
  r.bout=true;auto& b=r.rules;
  const char* keys[]={"seconds","need","max","intro","outro","stun","heavy","down","rise"};
  unsigned* vals[]={&b.round_seconds,&b.rounds_to_win,&b.max_rounds,&b.intro_steps,&b.outro_steps,&b.hitstun_steps,&b.knockdown_damage,&b.down_steps,&b.rise_steps};
  if(!field(13,"bout",v)||!digits(v,99,n)||n!=bout_version)return false;
  for(std::size_t i=0;i<9;++i){if(!field(14+i,keys[i],v)||!digits(v,100000,n))return false;*vals[i]=unsigned(n);}
  if(!valid_rules(b))return false;
  if(!field(23,"p1",r.fighter[0])||!field(24,"p2",r.fighter[1])||!field(25,"arena",r.arena))return false;
  if(!valid_replay_id(r.fighter[0])||!valid_replay_id(r.fighter[1])||!valid_replay_id(r.arena))return false;
 }
 const std::size_t fields=version==1?5:7;
 while(next(line)){
  const auto t=split(line);
  if(t.size()!=fields||r.steps.size()>=max_replay_steps)return false;
  ReplayStep s;std::size_t k=0;
  for(auto& p:s.pads){
   // v2: fixed 8 digits. v1 wrote %x: 1-8 lower-case digits, no leading zeros.
   if(!parse_hexfloat(t[k++],p.lx)||std::abs(p.lx)>1)return false;
   const auto& b=t[k];
   if(version==1?!(is_lower_hex(b,b.size())&&b.size()<=8&&(b.size()==1||b[0]!='0')):!is_lower_hex(b,8))return false;
   p.buttons=std::uint32_t(std::stoul(t[k++],nullptr,16));
   if(version==1)p.connected=true;
   else{if(t[k]!="0"&&t[k]!="1")return false;p.connected=t[k++]=="1";}
  }
  if(!is_lower_hex(t[k],16))return false;
  s.hash=std::stoull(t[k],nullptr,16);
  r.steps.push_back(s);
 }
 if(r.steps.empty())return false;
 out=std::move(r);
 return true;
}
}
