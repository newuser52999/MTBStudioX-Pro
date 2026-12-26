// Repeated presses of a fighting command. The dispatcher used to latch a
// command while it still matched anywhere in its max_age window, so a second
// press within 20 frames of the first never fired: tapping attack every six
// frames for a second gave one attack, and a press just after a move ended was
// lost if any press came during the move.
#include "../Source/Core/fighting_match_runtime.hpp"
#include <cstdio>
#include <random>
using namespace mtb::fighting;

static int fail(int code,const char* what){std::printf("check %d failed: %s\n",code,what);return code;}

static InputCommand single(std::uint64_t button,std::uint32_t min_hold=1){
 InputCommand c;c.steps.push_back({button,0,min_hold,0,false});return c;
}

int main(){
 constexpr std::uint64_t P=0x1000,DOWN=2,FWD=8;
 // 1. Taps every six frames: every tap fires, on its own first frame.
 {
  CommandDispatch d;if(!d.add({1,1,single(P)}))return fail(1,"add");
  int fired=0;std::uint64_t a=0;
  for(std::uint64_t f=0;f<60;++f){
   const bool press=f%6<2;
   if(!d.tick(f,press?P:0,a))return fail(1,"tick");
   if(a){if(a!=1||f%6!=0)return fail(1,"fired on the wrong frame");++fired;}
  }
  if(fired!=10)return fail(1,"ten taps should give ten attacks");
 }
 // 2. Holding fires once, also past max_age; a new press after it fires.
 {
  CommandDispatch d;d.add({1,1,single(P)});std::uint64_t a=0;int fired=0;
  for(std::uint64_t f=0;f<50;++f){d.tick(f,P,a);if(a)++fired;}
  if(fired!=1)return fail(2,"a held button fires once");
  d.tick(50,0,a);if(a)return fail(2,"release fires nothing");
  d.tick(51,P,a);if(a!=1)return fail(2,"a press after a hold fires");
 }
 // 3. A motion command needs the whole motion again, not only its last button.
 {
  InputCommand special;special.steps.push_back({DOWN,0,1,0,false});special.steps.push_back({FWD|P,0,1,0,false});
  special.max_age=20;special.max_gap=10;
  CommandDispatch d;d.add({7,5,special});std::uint64_t a=0;
  d.tick(0,DOWN,a);if(a)return fail(3,"down alone");
  d.tick(1,FWD|P,a);if(a!=7)return fail(3,"down, forward+punch fires");
  d.tick(2,0,a);d.tick(3,FWD|P,a);if(a)return fail(3,"forward+punch again reused the old down");
  d.tick(4,0,a);d.tick(5,DOWN,a);if(a)return fail(3,"down again alone");
  d.tick(6,FWD|P,a);if(a!=7)return fail(3,"a second full motion fires within max_age");
 }
 // 4. Priority: the special takes the inputs it shares with the jab; a later
 //    tap is a jab.
 {
  InputCommand special;special.steps.push_back({DOWN,0,1,0,false});special.steps.push_back({P,0,1,0,false});
  CommandDispatch d;d.add({1,1,single(P)});d.add({2,9,special});std::uint64_t a=0;
  d.tick(0,DOWN,a);d.tick(1,P,a);if(a!=2)return fail(4,"special wins");
  d.tick(2,P,a);if(a)return fail(4,"holding fires nothing more");
  d.tick(3,0,a);d.tick(4,P,a);if(a!=1)return fail(4,"a later tap is a jab");
 }
 // 5. clear() lets frames start over and the same frame fire again.
 {
  CommandDispatch d;d.add({1,1,single(P)});std::uint64_t a=0;
  d.tick(0,P,a);if(a!=1)return fail(5,"first");
  d.clear();d.tick(0,P,a);if(a!=1)return fail(5,"after clear");
 }
 // 6. Seeded random input: a one-step command fires exactly when a run of
 //    presses reaches min_hold, once per run, for several max_age values.
 {
  std::mt19937 rng(20261218);
  for(int round=0;round<400;++round){
   const std::uint32_t min_hold=1+rng()%4;
   InputCommand c=single(P,min_hold);c.max_age=1+rng()%40;
   if(c.max_age<min_hold)c.max_age=min_hold; // a run must fit in the window
   CommandDispatch d;d.add({1,1,c});std::uint64_t a=0;unsigned run=0;
   const unsigned press_bias=1+rng()%5;
   for(std::uint64_t f=0;f<800;++f){
    const bool press=rng()%6<press_bias;
    run=press?run+1:0;
    if(!d.tick(f,press?P:0,a))return fail(6,"tick");
    const bool expect=run==min_hold;
    if((a!=0)!=expect){
     std::printf("round %d frame %llu run %u min_hold %u max_age %u fired %llu\n",round,
      (unsigned long long)f,run,min_hold,c.max_age,(unsigned long long)a);
     return fail(6,"fired once per run, when the hold reached min_hold");
    }
   }
  }
 }
 // 7. In a match: a tap during a move is lost (the fighter is busy), but a tap
 //    after the move ended attacks again.
 {
  MatchRuntime m;if(!m.reset(TeamSize::Solo,1000))return fail(7,"reset");
  if(!m.add_command(1,{1,1,single(P)})||!m.add_move(1,{1,20,3,8}))return fail(7,"setup");
  HitboxWorld w; // no boxes: nobody is hit, the attack just runs
  mtb::input::GamepadState s{};s.connected=true;
  auto tick=[&](std::uint64_t f,bool press){s.buttons=press?P:0;return m.tick(1,f,s,w,1,2,100);};
  if(!tick(0,true)||!m.attacking(1))return fail(7,"first tap attacks");
  for(std::uint64_t f=1;f<25;++f)if(!tick(f,f==10))return fail(7,"tick");
  if(m.attacking(1))return fail(7,"the move ends after 20 frames");
  if(!tick(25,true)||!m.attacking(1))return fail(7,"a tap after the move attacks again");
 }
 std::puts("fighting_command_repress_test passed");
 return 0;
}
