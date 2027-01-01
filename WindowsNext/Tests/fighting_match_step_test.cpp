// Shared fixed-step match (fighting_match_step.hpp) and input replays
// (fighting_replay.hpp). The fixture was recorded by the Linux editor's fight
// view; on every host replaying it must reproduce each per-step state hash.
#include "../Source/Core/fighting_replay.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
using namespace mtb::fighting;
using mtb::input::GamepadState;

static std::string fixture(){
 // Next to this source (CMake passes an absolute __FILE__), else from the
 // repository root or the Tests folder.
 std::string dir=__FILE__;dir=dir.substr(0,dir.find_last_of("/\\")+1);
 for(const std::string& base:{dir,std::string("Tests/"),std::string("WindowsNext/Tests/"),std::string()}){
  std::ifstream in(base+"fixtures/fighting/round-v2.mtbreplay",std::ios::binary);
  if(!in)continue;
  std::ostringstream s;s<<in.rdbuf();return s.str();
 }
 return {};
}
static std::string fixture_v1(){
 std::string dir=__FILE__;dir=dir.substr(0,dir.find_last_of("/\\")+1);
 for(const std::string& base:{dir,std::string("Tests/"),std::string("WindowsNext/Tests/"),std::string()}){
  std::ifstream in(base+"fixtures/fighting/round-v1.mtbreplay",std::ios::binary);
  if(!in)continue;std::ostringstream s;s<<in.rdbuf();return s.str();
 }
 return {};
}
static GamepadState pad(double lx,std::uint32_t buttons){GamepadState p;p.connected=true;p.lx=lx;p.buttons=buttons;return p;}

int main(){
 // 1. The recorded round replays exactly, twice, from the text form.
 Replay r;
 const auto text=fixture();
 assert(!text.empty()&&from_text(text,r));
 assert(r.steps.size()==717&&r.cpu[1]==2);
 MatchState a,b;std::vector<std::uint64_t> ha,hb;
 const long ra=verify_replay(r,a,&ha),rb=verify_replay(r,b,&hb);
 if(ra!=-1)std::fprintf(stderr,"fixture diverged at step %ld (expected %016llx, got %016llx)\n",ra,
   (unsigned long long)r.steps[std::size_t(ra)].hash,(unsigned long long)(ha.empty()?0:ha.back()));
 assert(ra==-1&&rb==-1&&ha==hb);
 assert(a.stage.match().roster().round().state()==RoundState::TeamTwoWins);
 {std::string lf;for(char ch:text)if(ch!='\r')lf+=ch;assert(to_text(r)==lf);} // byte round-trip (CR ignored)

 // 2. A changed input is found at the step it changed.
 auto t=r;t.steps[10].pads[0].lx=0;MatchState c;assert(verify_replay(t,c)==10);

 // 3. Strict parsing.
 Replay bad;
 assert(!from_text("",bad)&&!from_text("mtb-fight-replay 3 step=1",bad)&&!from_text("mtb-fight-replay 2 step=1",bad));
 // Version 1 (no connected flag) is still read.
 {
  const std::string v1="mtb-fight-replay 1 step=1 arena=0x1.4p+9 walk=0x1.68p+7 dt=0x1.47ae147ae147bp-7 reach=0x1.ep+5 damage=100 hp=1000 team=1 seed=43 cpu1=-1 cpu2=2\n";
  Replay one;MatchState m1;reset_match(m1,one.config);
  const std::uint64_t h=(step_match(m1,{pad(1,8),pad(-1,0)},one.config),match_hash(m1));
  // v1 wrote buttons with %x (no padding), as the real v1 fixture did.
  char line[96];std::snprintf(line,sizeof line,"0x1p+0 8 -0x1p+0 0 %016llx\n",(unsigned long long)h);
  assert(from_text(v1+line,one)&&one.steps.size()==1&&one.steps[0].pads[1].connected);
  MatchState m2;assert(verify_replay(one,m2)==-1);
 }
 assert(!from_text(text+"0x1p+0 zz\n",bad));
 auto future=text;future.replace(future.find("step=1"),6,"step=9");assert(!from_text(future,bad));

 // 4. Guard quarters a landed jab (100 -> 25).
 auto trial=[](bool guard){
  MatchConfig cfg;MatchState m;assert(reset_match(m,cfg));
  for(int i=0;i<200&&m.positions[1].x-m.positions[0].x>70;++i)step_match(m,{pad(1,0),pad(0,0)},cfg);
  const auto block=pad(0,guard?std::uint32_t(preview_buttons::guard):0u);
  step_match(m,{pad(0,std::uint32_t(preview_buttons::attack)),block},cfg);
  for(int i=0;i<40;++i)step_match(m,{pad(0,0),block},cfg);
  return 1000-int(m.stage.match().roster().active_health(2)->hp);
 };
 assert(trial(false)==100&&trial(true)==25);

 // 5. CPU opponent: deterministic, level 0 idles, a CPU-vs-CPU round ends.
 {
  MatchConfig cfg;MatchState m1,m2;reset_match(m1,cfg);reset_match(m2,cfg);
  const CpuOpponent x{7,3},y{11,1};
  unsigned n=0;
  while(step_match(m1,{x.pad(m1,1),y.pad(m1,2)},cfg)&&n<20000){step_match(m2,{x.pad(m2,1),y.pad(m2,2)},cfg);assert(match_hash(m1)==match_hash(m2));++n;}
  assert(!fighting(m1)&&n<20000);
  MatchState idle;reset_match(idle,cfg);const CpuOpponent off{1,0};
  const auto g=off.pad(idle,2);assert(g.lx==0&&g.buttons==0);
  assert(off.pad(idle,0).buttons==0&&off.pad(idle,3).buttons==0); // bad team: idle pad, no out-of-range read
 }

 // 6. The round is over: no more steps, rematch restarts at full health.
 assert(!step_match(a,{pad(0,0),pad(0,0)},r.config));
 assert(reset_match(a,r.config)&&fighting(a)&&a.stage.match().roster().active_health(1)->hp==1000);
 // 7. Review corrections (each reproduced before its fix).
 {
  // F1/F2: CRLF checkouts and host printf differences must not matter. The
  // writer is portable (no printf %a), and parsed content round-trips.
  std::string crlf;for(char ch:text){if(ch=='\r')continue;if(ch=='\n')crlf+='\r';crlf+=ch;}
  Replay w;assert(from_text(crlf,w)&&w.steps.size()==r.steps.size());
  MatchState cw;assert(verify_replay(w,cw)==-1);
  assert(to_text(w)==to_text(r));
  assert(to_text(r).find(" arena=0x1.4p+9 ")!=std::string::npos); // exact portable spelling
  // F4: strict parser.
  auto line0=text.substr(0,text.find('\n')+1);
  auto with=[&](const std::string& step){return line0+step+"\n";};
  for(const char* bad2:{"nan 00000008 1 0x1p+0 00000000 1 0000000000000001","inf 00000008 1 0x1p+0 00000000 1 0000000000000001","0x1.8p+0 00000008 1 0x1p+0 00000000 1 0000000000000001",
        "1.0 00000008 1 0x1p+0 00000000 1 0000000000000001","0x1p+0 -1 1 0x1p+0 00000000 1 0000000000000001","0x1p+0 1ffffffff 1 0x1p+0 00000000 1 0000000000000001",
        "0x1p+0 00000008 1 0x1p+0 00000000 1 -1","0x1p+0 00000008 2 0x1p+0 00000000 1 0000000000000001","0x1p+0 00000008 1 0x1p+0 00000000 1 0000000000000001 extra"})
   assert(!from_text(with(bad2),bad));
  assert(!from_text(line0,bad));                                   // no steps
  auto neg=line0;neg.replace(neg.find("seed=43"),7,"seed=-5");
  assert(!from_text(neg+"0x1p+0 00000008 1 0x1p+0 00000000 1 0000000000000001\n",bad));
  auto cpu=line0;cpu.replace(cpu.find("cpu2=2"),6,"cpu2=9");assert(!from_text(cpu+"0x1p+0 00000008 1 0x1p+0 00000000 1 0000000000000001\n",bad));
  Replay badcfg=r;badcfg.config.dt=1;MatchState cb;assert(verify_replay(badcfg,cb)==-2);
  // F5: a disconnected pad survives the text form.
  Replay d;MatchState md;assert(reset_match(md,d.config));
  GamepadState off;off.connected=false;off.lx=1;off.buttons=0x1000;
  for(int i=0;i<300;++i)assert(record_step(md,d,{pad(1,0),off}));
  Replay back;assert(from_text(to_text(d),back));MatchState mb;assert(verify_replay(back,mb)==-1);
 }
 // 7b. The real v1 fixture (written by the first editor build) still reads,
 // verifies and converts to the v2 fixture.
 {Replay one;MatchState m1;assert(from_text(fixture_v1(),one)&&verify_replay(one,m1)==-1);
  std::string lf;for(char ch:text)if(ch!='\r')lf+=ch;assert(to_text(one)==lf);}
 // 8. Second review: one spelling per replay (canonical bytes only), and
 // non-finite pads are never recorded.
 {
  const auto head=text.substr(0,text.find('\n')+1);
  const std::string good="0x1p+0 00000008 1 -0x1p+0 00000000 1 f69ff385275caa58";
  Replay one;assert(from_text(head+good+"\n",one));
  for(const char* alt:{"0x1.0p+0 00000008 1 -0x1p+0 00000000 1 f69ff385275caa58","0x2p-1 00000008 1 -0x1p+0 00000000 1 f69ff385275caa58",
        "0x1p-0 00000008 1 -0x1p+0 00000000 1 f69ff385275caa58","0x1p+0 8 1 -0x1p+0 00000000 1 f69ff385275caa58",
        "0x1p+0 0000000A 1 -0x1p+0 00000000 1 f69ff385275caa58","0x1p+0 00000008 1 -0x1p+0 00000000 1 F69FF385275CAA58",
        "0x1p+0 00000008 1 -0x1p+0 00000000 1 f69ff385275caa58 "})
   assert(!from_text(head+alt+"\n",bad));
  for(const char* h:{"arena=0x1.40p+9","arena=0x1.4p9","arena=0x1.4p+09","arena=0xa.0p+6","damage=0100","seed=043"}){
   auto alt=head;const std::string key=std::string(h).substr(0,std::string(h).find('=')+1);
   const auto at=alt.find(key);alt.replace(at,alt.find(' ',at)-at,h);
   assert(!from_text(alt+good+"\n",bad));
  }
  auto v02=head;v02.replace(v02.find(" 2 "),3," 02 ");assert(!from_text(v02+good+"\n",bad));
  Replay nan;MatchState mn;reset_match(mn,nan.config);
  assert(!record_step(mn,nan,{pad(std::nan(""),0),pad(0,0)})&&nan.steps.empty());
 }
 std::puts("fighting_match_step ok");
}
