// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
#include "../Source/Core/preview_pacing.hpp"
// The public branch has no MTBX V10 world. The optional explicit private
// integration build enables the unchanged physics-state parity regression.
#ifdef MTB_TEST_PRIVATE_MTBX_V10
#include "../Source/Core/mtbx_physics_v10.hpp"
#include <algorithm>
#endif
#include <cstdio>
#include <limits>

using namespace mtb;
#ifdef MTB_TEST_PRIVATE_MTBX_V10
using namespace mtb::mtbx::v10;
#endif
using Ns=PreviewDeadlines::Ns;
using TP=PreviewDeadlines::Clock::time_point;
using U=std::uint64_t;
static unsigned checks=0,failures=0;
#define CHECK(x) do{++checks;if(!(x)){++failures;std::fprintf(stderr,"line %d: %s\n",__LINE__,#x);}}while(0)
static TP at_ns(U ns){return TP{Ns{static_cast<std::int64_t>(ns)}};}
static U ceil_slots(U i,PresentationRate r){
 return (i*1000000000ull*r.denominator+r.numerator-1)/r.numerator;
}
static void cadence(PresentationRate r,U frames){
 PreviewDeadlines c;CHECK(c.set_rate(r));
 U now=0;
 for(U i=1;i<=frames;++i){
  const auto delay=c.next(at_ns(now));CHECK(delay.count()>0);
  now+=static_cast<U>(delay.count());
  CHECK(now==ceil_slots(i,r));
  CHECK(c.skipped()==0);
 }
 CHECK(c.running());
}
// Independent absolute-time oracle under jitter. Exercise late and early
// calls without accumulating deadline error or losing scheduled slots.
static void jitter(PresentationRate r){
 PreviewDeadlines c;CHECK(c.set_rate(r));
 U due=ceil_slots(1,r),slot=1,skips=0,total=0,seed=15237;
 CHECK(c.next(at_ns(0)).count()==static_cast<std::int64_t>(due));
 for(unsigned i=0;i<2500;++i){
  seed=seed*6364136223846793005ull+1;
  total+=seed%95000000ull;
  if(total>=due){
   U next=total*r.numerator/(1000000000ull*r.denominator)+1;
   skips+=next-slot-1;slot=next;due=ceil_slots(slot,r);
  }
  const auto delay=c.next(at_ns(total));
  CHECK(delay.count()>0&&total+static_cast<U>(delay.count())==due);
  CHECK(c.skipped()==skips);
 }
}
#ifdef MTB_TEST_PRIVATE_MTBX_V10
static U simulation(PresentationRate r){
 PreviewDeadlines c;CHECK(c.set_rate(r));
 FixedClock fixed;
 World world;
 ParticleDesc p;p.position={0,10,0};auto id=world.add_particle(p);CHECK(id!=0);
 CHECK(world.add_plane({0,1,0},0));
 U total=0,ticks=0;constexpr U end=10000000000ull;
 while(total<end){
  const U dt=(std::min)(end-total,static_cast<U>(c.next(at_ns(total)).count()));
  total+=dt;
  const auto n=fixed.advance(dt);
  for(unsigned i=0;i<n;++i)world.step();
  ticks+=n;
 }
 CHECK(ticks==1200);CHECK(fixed.dropped_steps()==0);CHECK(fixed.alpha()==0.0);
 return world.state_hash();
}
#endif
int main(){
 const PresentationRate rates[]={{24,1},{25,1},{30,1},{50,1},{60,1},{90,1},{120,1},
  {144,1},{165,1},{180,1},{240,1},{320,1},{360,1},{480,1},{500,1},{1000,1},{12345,1},
  {24000,1001},{30000,1001},{60000,1001},{120000,1001},{1000000000,1}};
 for(auto r:rates)cadence(r,10000);
 for(auto r:{PresentationRate{24,1},PresentationRate{60,1},PresentationRate{240,1},PresentationRate{320,1},PresentationRate{480,1},PresentationRate{60000,1001},PresentationRate{1000000,1}})jitter(r);
 CHECK(kPresentationPresets.back()==320);
 for(auto fps:kPresentationPresets)CHECK((PresentationRate{fps,1}.valid()));
 CHECK((PresentationRate{1000,1}.valid())); // future custom compatibility, not a preset
 // Automatic, fixed, unlimited and invalid selections.
 PresentationChoice choice;
 CHECK(choice.valid()&&choice.limited()&&choice.cap({240,1})->numerator==240);
 CHECK(choice.cap({0,0})->numerator==60);
 choice.mode=PresentationMode::Fixed;choice.fixed={480,1};
 CHECK(choice.valid()&&choice.cap()->numerator==480);
 choice.fixed={1,0};CHECK(!choice.valid()&&!choice.cap());
 choice.mode=PresentationMode::Unlimited;CHECK(choice.valid()&&!choice.limited()&&!choice.cap());
 choice.mode=static_cast<PresentationMode>(99);CHECK(!choice.valid()&&!choice.cap());
 // A failed setting does not disrupt a live cadence. Early rearm does
 // not advance to the next slot; a clock moving backwards resets origin.
 PreviewDeadlines c;
 CHECK(c.next(at_ns(0))==Ns{16666667});
 CHECK(c.next(at_ns(5000000))==Ns{11666667});
 CHECK(!c.set_rate({0,1})&&!c.set_rate({1,2})&&!c.set_rate({1,0})&&c.running());
 CHECK(c.next(at_ns(16666667))==Ns{16666667});
 CHECK(c.next(at_ns(1000000))==Ns{16666667});
 CHECK(c.set_rate({240,1})&&!c.running());
 CHECK(c.next(at_ns(2000000))==Ns{4166667});
 CHECK(!c.overdue(at_ns(106166666)));CHECK(c.overdue(at_ns(106166667)));
 // Stall in fractional-rate mode: exact next rational slot, no catch-up.
 PreviewDeadlines late;PresentationRate fractional{60000,1001};CHECK(late.set_rate(fractional));
 CHECK(late.next(at_ns(0)).count()==static_cast<std::int64_t>(ceil_slots(1,fractional)));
 constexpr U stall=9876543210123ull;
 U expected=stall*fractional.numerator/(1000000000ull*fractional.denominator)+1;
 // This multiplication fits for this test's duration. The clock itself
 // does not require it, even with multi-year delays.
 CHECK(expected>1);
 CHECK(stall+static_cast<U>(late.next(at_ns(stall)).count())==ceil_slots(expected,fractional));
 CHECK(late.skipped()==expected-2);
 CHECK(late.next(at_ns(ceil_slots(expected,fractional))).count()==
       static_cast<std::int64_t>(ceil_slots(expected+1,fractional)-ceil_slots(expected,fractional)));
 late.pause();CHECK(!late.running());CHECK(late.next(at_ns(5)).count()==static_cast<std::int64_t>(ceil_slots(1,fractional)));
 // One-hour stall at representational maximum frame rate; no per-slot loop.
 PreviewDeadlines fast;CHECK(fast.set_rate({1000000000,1}));CHECK(fast.next(at_ns(0))==Ns{1});
 constexpr U hour=3600000000000ull;
 CHECK(fast.next(at_ns(hour))==Ns{1});CHECK(fast.skipped()==hour-1);
 // Verify negative origins and a clock value near the signed boundary.
 PreviewDeadlines edge;CHECK(edge.set_rate({1000000000,1}));
 CHECK(edge.next(TP{Ns{-42}})==Ns{1});
 CHECK(edge.next(TP{Ns{-41}})==Ns{1});
 const auto maximum=(std::numeric_limits<std::int64_t>::max)();
 CHECK(edge.next(TP{Ns{maximum-1}})==Ns{1});
 CHECK(edge.next(TP{Ns{maximum}})==Ns{1});CHECK(!edge.running());
#ifdef MTB_TEST_PRIVATE_MTBX_V10
 // Actual MTBX simulation state is identical between presentation targets.
 const U reference=simulation({60,1});
 for(auto r:{PresentationRate{120,1},PresentationRate{240,1},PresentationRate{320,1},PresentationRate{480,1},PresentationRate{1000,1},fractional})
  CHECK(simulation(r)==reference);
#endif
 // Existing DXGI permission semantics remain separate from cadence.
 PreviewPacing pacing;pacing.reset(true);
 CHECK(!pacing.admit(PreviewPacing::Poll::Busy,at_ns(0)));
 CHECK(pacing.admit(PreviewPacing::Poll::Ready,at_ns(1)));
 pacing.submitted();
 CHECK(pacing.needs_signal());CHECK(pacing.admit(PreviewPacing::Poll::Failed,at_ns(2))&&!pacing.enabled());
#ifdef MTB_TEST_PRIVATE_MTBX_V10
 std::printf("unified_presentation_clock_test: %u checks, %u failures, physics hash=%llu\n",
             checks,failures,static_cast<unsigned long long>(reference));
#else
 std::printf("unified_presentation_clock_test: %u checks, %u failures (presentation only; MTBX parity not run)\n",
             checks,failures);
#endif
 return failures?1:0;
}
