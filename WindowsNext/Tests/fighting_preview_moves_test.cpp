// Fighting preview move set: the jab and the quarter-circle special that
// main.cpp registers for both fighters, read relative to facing. Before this
// the preview had one jab per fighter, so motion commands never reached the
// screen. Checks the pad mirroring, which way each fighter faces, that the
// special comes out on either side with the stick or the d-pad, that the same
// motion away from the opponent gives only a jab, that a held or mashed button
// never repeats the special, the move's own damage, and a random soak in which
// every special has the motion behind it.
#include "../Source/Core/fighting_preview_moves.hpp"
#include "../Source/Core/fighting_dynamic_hitboxes.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>
using namespace mtb::fighting;
using Pad=mtb::input::GamepadState;
using Pos=std::array<mtb::scene2d::Bounds,2>;

static int fail(int code,const char* what){std::printf("check %d failed: %s\n",code,what);return code;}

static Pad stick(double lx,double ly,bool a){Pad p;p.connected=true;p.lx=lx;p.ly=ly;p.buttons=a?0x1000u:0u;return p;}
static Pad dpad(std::uint32_t bits,bool a){Pad p;p.connected=true;p.buttons=bits|(a?0x1000u:0u);return p;}
static Pad neutral(){return stick(0,0,false);}

struct Arena{
 MatchRuntime match;Pos pos{{{100,0,40,100},{180,0,40,100}}};PreviewFacing facing;HitboxWorld world;std::uint64_t frame=0;
 bool start(){
  facing.reset();facing.update(pos);
  if(!match.reset(TeamSize::Solo,1000,true))return false;
  return add_preview_moves(match,1)&&add_preview_moves(match,2)&&build_fighter_hitboxes(pos,60,world);
 }
 // Ticks `team` with `pad` as main.cpp does (mirrored when facing left), the
 // other team idle. Returns the damage landed by `team` on this frame.
 unsigned tick(unsigned team,const Pad& pad){
  ++frame;facing.update(pos);
  const Pad rel=facing_relative(pad,facing.faces_left(team));
  unsigned dealt=0;
  for(unsigned t=1;t<=2;++t){
   const bool ok=match.tick(t,frame,t==team?rel:neutral(),world,t==1?1:3,t==1?4:2,100);
   if(!ok)return 9999;
   if(t==team&&match.last_hit(t).landed)dealt=match.last_hit(t).damage;
  }
  return dealt;
 }
 // Plays `inputs` and then idles until every move has ended; returns every
 // hit `team` landed, in order.
 std::vector<unsigned> play(unsigned team,const std::vector<Pad>& inputs){
  std::vector<unsigned> hits;
  auto note=[&](unsigned d){if(d)hits.push_back(d);};
  for(const auto& p:inputs)note(tick(team,p));
  for(int i=0;i<60;++i)note(tick(team,neutral()));
  return hits;
 }
};

// Down, down-forward, forward + attack, for a fighter whose forward is `dir`
// (+1 right, -1 left), on the stick.
static std::vector<Pad> qcf_stick(double dir,unsigned hold=2){
 std::vector<Pad> v;
 for(unsigned i=0;i<hold;++i)v.push_back(stick(0,-1,false));
 for(unsigned i=0;i<hold;++i)v.push_back(stick(dir,-1,false));
 for(unsigned i=0;i<hold;++i)v.push_back(stick(dir,0,true));
 return v;
}

int main(){
 const double nan=std::numeric_limits<double>::quiet_NaN();
 // 1. Mirroring: facing right changes nothing; facing left swaps left and
 //    right on the d-pad and stick and nothing else; NaN stays NaN.
 {
  const Pad p=dpad(0x4|0x1000|0x2,false);
  Pad r=facing_relative(p,false);
  if(r.buttons!=p.buttons||r.lx!=p.lx)return fail(1,"right-facing pad changed");
  Pad l=facing_relative(p,true);
  if(l.buttons!=(0x8u|0x1000u|0x2u))return fail(1,"left not swapped to forward");
  if(facing_relative(dpad(0x8,false),true).buttons!=0x4u)return fail(1,"right not swapped to back");
  if(facing_relative(dpad(0x4|0x8,false),true).buttons!=(0x4u|0x8u))return fail(1,"both held must stay both");
  Pad s=stick(0.7,-0.3,true);s.rx=0.2;s.lt=0.9;
  Pad m=facing_relative(s,true);
  if(m.lx!=-0.7||m.ly!=-0.3||m.rx!=0.2||m.lt!=0.9||m.buttons!=0x1000u||!m.connected)return fail(1,"stick mirror");
  if(!std::isnan(facing_relative(stick(nan,0,false),true).lx))return fail(1,"NaN stick");
  if(fighting_buttons(facing_relative(stick(0.9,0,false),true))!=0x4u)return fail(1,"mirrored stick reads back");
 }
 // 2. Facing: each fighter faces the other; level or bad centres keep it.
 {
  PreviewFacing f;
  if(f.faces_left(1)||!f.faces_left(2)||f.faces_left(0)||f.faces_left(3))return fail(2,"defaults");
  Pos p{{{400,0,40,100},{100,0,40,100}}};f.update(p);
  if(!f.faces_left(1)||f.faces_left(2))return fail(2,"crossed over");
  p[1].x=400;f.update(p);
  if(!f.faces_left(1)||f.faces_left(2))return fail(2,"level centres must keep facing");
  p[0].x=nan;f.update(p);
  if(!f.faces_left(1)||f.faces_left(2))return fail(2,"NaN must keep facing");
  p[0].x=10;p[1].x=20;p[1].width=100;f.update(p); // centres 30 and 70
  if(f.faces_left(1)||!f.faces_left(2))return fail(2,"back again");
  f.reset();if(f.faces_left(1)||!f.faces_left(2))return fail(2,"reset");
 }
 // 3. Registration: both teams get both moves; a second call is refused.
 {
  Arena a;if(!a.start())return fail(3,"start");
  if(add_preview_moves(a.match,1))return fail(3,"duplicate ids must be refused");
  if(add_preview_moves(a.match,0)||add_preview_moves(a.match,3))return fail(3,"bad team");
  if(!valid_command(preview_special_command())||!valid_command(preview_jab_command()))return fail(3,"commands valid");
 }
 // 4. A jab deals the caller's 100; P1 (facing right) quarter-circle
 //    forward on the stick deals the special's 180, once.
 {
  Arena a;if(!a.start())return fail(4,"start");
  auto h=a.play(1,{stick(0,0,true)});
  if(h!=std::vector<unsigned>{100})return fail(4,"jab");
  h=a.play(1,qcf_stick(1));
  if(h!=std::vector<unsigned>{preview_special_damage})return fail(4,"P1 special");
  if(a.match.roster().active_health(2)->hp!=1000-100-preview_special_damage)return fail(4,"P2 health");
 }
 // 5. P2 faces left: the same motion towards P1 (down, down-left, left+A)
 //    is the special; the motion away from P1 is only a jab. On the d-pad.
 {
  Arena a;if(!a.start())return fail(5,"start");
  std::vector<Pad> towards{dpad(2,false),dpad(2,false),dpad(2|4,false),dpad(4,true)};
  if(a.play(2,towards)!=std::vector<unsigned>{preview_special_damage})return fail(5,"P2 special towards P1");
  std::vector<Pad> away{dpad(2,false),dpad(2,false),dpad(2|8,false),dpad(8,true)};
  if(a.play(2,away)!=std::vector<unsigned>{100})return fail(5,"P2 motion away must be a jab");
  // P1 with a motion towards its back is a jab too.
  if(a.play(1,qcf_stick(-1))!=std::vector<unsigned>{100})return fail(5,"P1 back motion must be a jab");
 }
 // 6. After crossing over, P1 faces left: the left motion is its special.
 {
  Arena a;a.pos={{{400,0,40,100},{330,0,40,100}}};if(!a.start())return fail(6,"start");
  if(!a.facing.faces_left(1))return fail(6,"facing");
  if(a.play(1,qcf_stick(-1))!=std::vector<unsigned>{preview_special_damage})return fail(6,"crossed special");
  if(a.play(1,qcf_stick(1))!=std::vector<unsigned>{100})return fail(6,"crossed back motion");
 }
 // 7. Forward held a few frames before the attack still counts; attack held
 //    for a second gives one special and nothing more; a gap too long or a
 //    motion too old gives a jab.
 {
  Arena a;if(!a.start())return fail(7,"start");
  std::vector<Pad> v{stick(0,-1,false),stick(1,-1,false)};
  for(int i=0;i<5;++i)v.push_back(stick(1,0,false));
  for(int i=0;i<100;++i)v.push_back(stick(1,0,true));
  if(a.play(1,v)!=std::vector<unsigned>{preview_special_damage})return fail(7,"held attack");
  // Attack pressed early, on down-forward, is a jab at once (the special
  // cannot cut into it, and holding attack to forward does not add one).
  std::vector<Pad> early{stick(0,-1,false),stick(1,-1,true),stick(1,-1,true),stick(1,0,true)};
  if(a.play(1,early)!=std::vector<unsigned>{100})return fail(7,"attack on down-forward is a jab");
  std::vector<Pad> late{stick(0,-1,false),stick(1,-1,false)};
  for(int i=0;i<12;++i)late.push_back(neutral());
  late.push_back(stick(1,0,true));
  if(a.play(1,late)!=std::vector<unsigned>{100})return fail(7,"gap over max_gap");
  std::vector<Pad> slow;
  for(int i=0;i<20;++i)slow.push_back(stick(0,-1,false));
  for(int i=0;i<20;++i)slow.push_back(stick(1,-1,false));
  slow.push_back(stick(1,0,true));
  if(a.play(1,slow)!=std::vector<unsigned>{100})return fail(7,"motion older than max_age");
 }
 // 8. Mashing attack after one motion: the special comes out once, the
 //    later presses are jabs (each move must end before the next starts).
 {
  Arena a;if(!a.start())return fail(8,"start");
  auto v=qcf_stick(1,1);
  for(int k=0;k<40;++k){v.push_back(neutral());v.push_back(neutral());v.push_back(stick(0,0,true));}
  const auto h=a.play(1,v);
  unsigned specials=0;for(auto d:h)if(d==preview_special_damage)++specials;else if(d!=100)return fail(8,"odd damage");
  if(specials!=1||h.front()!=preview_special_damage||h.size()<2)return fail(8,"one special then jabs");
 }
 // 9. Soak: random pads, positions and cross-ups. A model of each fighter's
 //    command history (relative to facing, idle frames while the other
 //    fighter acts, cleared when the pad drops out as GamepadDispatch does)
 //    must hold the full motion whenever a move that lands 180 started.
 //    Damage is only ever 100 or 180, and health never rises.
 {
  std::uint64_t s=0x243f6a8885a308d3ull;
  auto next=[&]{s^=s<<13;s^=s>>7;s^=s<<17;return s;};
  unsigned specials=0,jabs=0;
  const auto special=preview_special_command();
  for(unsigned round=0;round<300;++round){
   Arena a;
   a.pos[0].x=double(next()%500);a.pos[1].x=a.pos[0].x+(next()&1?70.0:-70.0);
   if(a.pos[1].x<0)a.pos[1].x+=140;
   if(!a.start())return fail(9,"start");
   std::array<InputBuffer,2> model{{InputBuffer(120),InputBuffer(120)}};
   std::array<bool,2> started_by_motion{};
   std::array<int,2> script{};
   for(unsigned f=0;f<400;++f){
    const unsigned team=1+unsigned(next()%2);
    Pad p;p.connected=next()%40!=0;
    const auto pick=next()%10;
    if(pick<3){const double dirs[]={-1,0,1};p.lx=dirs[next()%3];p.ly=dirs[next()%3];}
    else if(pick<6)p.buttons=std::uint32_t(next()%16);
    else if(pick==6)p.lx=nan;
    if(next()%3==0)p.buttons|=0x1000u;
    // Now and then a scripted motion, towards or away from the other
    // fighter, spread over this fighter's next turns.
    auto& sc=script[team-1];
    if(!sc&&next()%12==0)sc=next()&1?3:-3;
    if(sc){
     const double fwd=(a.facing.faces_left(team)?-1.0:1.0)*(sc>0?1:-1);
     const int k=sc>0?sc:-sc;
     p=k==3?stick(0,-1,false):k==2?stick(fwd,-1,false):stick(fwd,0,true);
     sc+=sc>0?-1:1;
    }
    if(next()%50==0)std::swap(a.pos[0].x,a.pos[1].x); // a cross-up
    if(!build_fighter_hitboxes(a.pos,60,a.world))return fail(9,"world");
    const unsigned other=3-team;
    const unsigned before=a.match.roster().active_health(other)->hp;
    std::array<bool,2> was{a.match.attacking(1),a.match.attacking(2)};
    a.facing.update(a.pos);
    const auto rel=fighting_buttons(facing_relative(p,a.facing.faces_left(team)));
    const unsigned dealt=a.tick(team,p);
    if(dealt==9999){if(a.match.roster().round().state()!=RoundState::Fighting)break;return fail(9,"tick refused");}
    for(unsigned t=1;t<=2;++t){
     auto& m=model[t-1];
     if(t==team&&!p.connected)m.clear();else m.push(a.frame,t==team?rel:0);
     if(!was[t-1]&&a.match.attacking(t)){
      if(t!=team||!(rel&0x1000))return fail(9,"move without an attack press");
      started_by_motion[t-1]=m.matches(special);
     }
    }
    if(dealt){
     if(dealt==preview_special_damage){++specials;if(!started_by_motion[team-1])return fail(9,"special without the motion");}
     else if(dealt==100)++jabs;
     else if(!a.match.last_hit(team).knocked_out||dealt>preview_special_damage)return fail(9,"damage"); // a finishing blow takes what is left
    }
    if(a.match.roster().round().state()!=RoundState::Fighting)break;
    const auto* hp=a.match.roster().active_health(other);
    if(hp&&hp->hp>before)return fail(9,"health rose");
   }
  }
  if(!specials||!jabs)return fail(9,"soak must land both moves");
  std::printf("soak: %u specials, %u jabs\n",specials,jabs);
 }
 std::puts("fighting_preview_moves_test passed");
 return 0;
}
