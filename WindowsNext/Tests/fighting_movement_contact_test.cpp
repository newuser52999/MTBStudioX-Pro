// Fighter walking edge cases: pushing into the opponent, bad stick readings,
// walls, overlapping starts and jumping fighters.
#include "../Source/Core/fighting_movement.hpp"
#include <cmath>
#include <limits>
using mtb::fighting::move_fighters;
using Pads=std::array<mtb::input::GamepadState,2>;
using Pos=std::array<mtb::scene2d::Bounds,2>;
static Pads pads(double a,double b,bool ca=true,bool cb=true){Pads s{};s[0].connected=ca;s[0].lx=a;s[1].connected=cb;s[1].lx=b;return s;}
static bool near(double a,double b){return std::abs(a-b)<1e-9;}
int main(){
 const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
 // 1. Touching fighters: P1 holds right into P2 while P2 walks away. Before,
 //    the combined step overlapped and was refused, so P2 could not escape
 //    while P1 walked faster than P2.
 Pos p{{{100,0,40,100},{140,0,40,100}}};
 if(!move_fighters(p,pads(1,0.5),640,180,0.01)||!near(p[0].x,100.9)||!near(p[1].x,140.9))return 1;
 // 2. P1 pushes, P2 holds still: P1 stays at contact, P2 does not move.
 p={{{100,0,40,100},{140,0,40,100}}};
 for(int k=0;k<50;++k)if(!move_fighters(p,pads(1,0),640,180,0.01))return 2;
 if(p[0].x!=100||p[1].x!=140)return 3;
 // 3. P2 retreats left into P1 (P2 is on the right): P1 is unaffected, P2 waits.
 if(!move_fighters(p,pads(0,-1),640,180,0.01)||p[0].x!=100||p[1].x!=140)return 4;
 // 4. Walking toward each other from a gap closes it exactly and shares the remainder.
 p={{{100,0,40,100},{150,0,40,100}}};
 if(!move_fighters(p,pads(1,-1),640,600,0.0125)||!near(p[0].x,105)||!near(p[1].x,145))return 5;
 if(p[0].intersects(p[1]))return 6;
 // 5. One mover covers the whole gap and stops at contact.
 p={{{100,0,40,100},{150,0,40,100}}};
 if(!move_fighters(p,pads(1,0),640,1000,0.02)||!near(p[0].x,110)||p[1].x!=150)return 7;
 // 6. A NaN or infinite stick counts as centred; the other fighter still walks.
 p={{{100,0,40,100},{300,0,40,100}}};
 if(!move_fighters(p,pads(nan,1),640,100,0.1)||p[0].x!=100||!near(p[1].x,310))return 8;
 if(!move_fighters(p,pads(1,-inf),640,100,0.1)||!near(p[0].x,110)||!near(p[1].x,310))return 9;
 // 7. A disconnected pad with garbage stick data is ignored.
 if(!move_fighters(p,pads(1,nan,true,false),640,100,0.1)||!near(p[0].x,120)||!near(p[1].x,310))return 10;
 // 8. Dead zone and clamped stick.
 if(!move_fighters(p,pads(0.1,-7),640,100,0.1)||!near(p[0].x,120)||!near(p[1].x,300))return 11;
 // 9. Walls still hold both fighters inside the arena.
 p={{{5,0,40,100},{590,0,40,100}}};
 if(!move_fighters(p,pads(-1,1),640,180,0.1)||p[0].x!=0||p[1].x!=600)return 12;
 // 10. A fighter against the wall and an opponent pinning it: nobody moves through.
 p={{{0,0,40,100},{40,0,40,100}}};
 if(!move_fighters(p,pads(-1,-1),640,180,0.1)||p[0].x!=0||p[1].x!=40)return 13;
 // 11. Overlapping start (e.g. an old position): only moves apart are taken.
 p={{{100,0,40,100},{120,0,40,100}}};
 if(!move_fighters(p,pads(1,-1),640,100,0.1)||p[0].x!=100||p[1].x!=120)return 14;
 if(!move_fighters(p,pads(-1,1),640,100,0.1)||!near(p[0].x,90)||!near(p[1].x,130))return 15;
 // 12. A fighter in the air (no vertical overlap) may walk over the other
 //     but never past it, so sides stay the same.
 p={{{100,-200,40,100},{160,0,40,100}}};
 if(!move_fighters(p,pads(1,0),640,1000,0.05)||!near(p[0].x,150))return 16;
 if(!move_fighters(p,pads(1,0),640,1000,0.05)||!near(p[0].x,160)||p[1].x!=160)return 17;
 if(!(p[0].x<=p[1].x))return 18;
 // 13. Invalid arguments are refused and leave positions alone.
 Pos before=p;
 if(move_fighters(p,pads(1,1),nan,100,0.1)||move_fighters(p,pads(1,1),640,-1,0.1)||
    move_fighters(p,pads(1,1),640,100,0.3)||move_fighters(p,pads(1,1),640,100,-0.1))return 19;
 Pos bad=p;bad[1].width=0;
 if(move_fighters(bad,pads(1,1),640,100,0.1))return 20;
 if(p[0].x!=before[0].x||p[1].x!=before[1].x)return 21;
 // 14. Long run of opposite pushing never lets the fighters overlap.
 p={{{0,0,40,100},{600,0,40,100}}};
 for(int k=0;k<1000;++k){
  if(!move_fighters(p,pads(1,-1),640,173,0.0137))return 22;
  if(p[0].intersects(p[1])||p[0].x>p[1].x||p[0].x<0||p[1].x>600)return 23;
 }
 if(!near(p[1].x-p[0].x,40))return 24;
 // 15. Fighter 2 starting on the left is handled the same way.
 p={{{300,0,40,100},{260,0,40,100}}};
 if(!move_fighters(p,pads(-1,1),640,180,0.1)||p[0].x!=300||p[1].x!=260)return 25;
 if(!move_fighters(p,pads(1,1),640,100,0.1)||!near(p[0].x,310)||!near(p[1].x,270))return 26;
 // 16. Stopping at contact must not overlap by one rounding step. Before, the
 //     gap was checked as a difference (57.66-17.66 >= 40) while
 //     Bounds::intersects adds (17.66+40 > 57.66), so the fighters overlapped.
 p={{{17.6,0,40,100},{17.6+40.06,0,40,100}}};
 if(!move_fighters(p,pads(1,0),640,180,0.01)||p[0].intersects(p[1])||p[0].x<17.6||p[1].x!=17.6+40.06)return 27;
 return 0;
}
