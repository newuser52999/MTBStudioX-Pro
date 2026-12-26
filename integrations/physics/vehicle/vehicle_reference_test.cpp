#include "vehicle_reference.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
using namespace mtb::vehicle::reference;
static bool near(double a,double b,double tol=1e-10){
 return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=tol*std::max({1.0,std::abs(a),std::abs(b)});
}
int main(){
 for(double s:{-1.5,-1.0,-.2,-.01,0.0,.01,.2,1.0,1.5}){
  const double f=pacejka_magic(s,10,1.9,8000,.97),n=pacejka_magic(-s,10,1.9,8000,.97);
  assert(near(f,-n));assert(std::abs(f)<=8000.0+1e-8);
 }
 TireParameters p;
 for(int i=0;i<=200;++i){
  const double k=-1.5+3.0*i/200.0,a=-1.2+2.4*i/200.0;
  const auto f=combined_slip_force(k,a,p,4000,.95);
  assert(std::isfinite(f.longitudinal)&&std::isfinite(f.lateral));
  assert(std::hypot(f.longitudinal,f.lateral)<=3800.0+1e-8);
 }
 assert(relax_slip(.25,-.5,0,.4,.01)==.25);
 assert(near(relax_slip(0,1,2,.5,100),1.0));
 assert(near(relax_slip(0,1,1,1,1e-12),1e-12,1e-14));
 assert(near(suspension_force({1000,100,1},1.1,0).force_magnitude,100));
 assert(near(suspension_force({1000,100,1},1,2).force_magnitude,200));
 assert(!std::isfinite(pacejka_magic(std::numeric_limits<double>::quiet_NaN(),10,1.9,1,.97)));
 assert(!std::isfinite(relax_slip(0,1,1,0,.01)));
 assert(!std::isfinite(combined_slip_force(0,0,p,-1,.9).longitudinal));
 assert(!std::isfinite(suspension_force({-1,1,1},1,0).force_magnitude));
 // Anti-roll pair must conserve net force and reverse under swapped travel.
 {
  const auto a=anti_roll_pair({1000,100,0},.02,-.01,.3,-.1);
  assert(std::isfinite(a.left_force)&&std::isfinite(a.right_force));
  assert(near(a.left_force,-a.right_force));
  assert(a.left_force<0&&a.right_force>0);
  const auto swapped=anti_roll_pair({1000,100,0},-.01,.02,-.1,.3);
  assert(near(swapped.left_force,a.right_force));
  assert(near(swapped.right_force,a.left_force));
  const auto rest=anti_roll_pair({1000,100,0},.02,.02,.1,.1);
  assert(rest.left_force==0&&rest.right_force==0);
  const auto invalid=anti_roll_pair({-1,100,0},.02,-.01,.3,-.1);
  assert(!std::isfinite(invalid.left_force)&&!std::isfinite(invalid.right_force));
 }
 // Viscous LSD uses an exact exponential relaxation and equal/opposite axle torque.
 {
  double wl=40.0,wr=10.0;
  const double before=2.0*wl+4.0*wr;
  assert(step_viscous_lsd(wl,wr,2.0,4.0,8.0,0.1));
  assert(near(2.0*wl+4.0*wr,before,1e-12));
  assert(wl<40.0&&wr>10.0&&wl>wr);
  const double after_delta=wr-wl;
  const double expected_delta=30.0*std::exp(-8.0*(1.0/2.0+1.0/4.0)*0.1);
  assert(near(after_delta,-expected_delta,1e-12));
  // No overshoot even for a very large timestep.
  assert(step_viscous_lsd(wl,wr,2.0,4.0,8.0,1000.0));
  assert(near(wl,wr,1e-12));
 }
 // Identical wheel speeds remain unchanged; zero lock coefficient is a no-op.
 {
  double wl=12.5,wr=12.5;
  assert(step_viscous_lsd(wl,wr,3.0,7.0,100.0,10.0));
  assert(wl==12.5&&wr==12.5);
  wl=20;wr=-5;
  assert(step_viscous_lsd(wl,wr,3.0,7.0,0.0,10.0));
  assert(wl==20&&wr==-5);
 }
 // Invalid data is rejected transactionally.
 {
  double wl=20,wr=-5;
  assert(!step_viscous_lsd(wl,wr,0.0,7.0,1.0,.01));
  assert(wl==20&&wr==-5);
  assert(!step_viscous_lsd(wl,wr,3.0,7.0,-1.0,.01));
  assert(wl==20&&wr==-5);
  assert(!step_viscous_lsd(wl,wr,3.0,7.0,1.0,
                           std::numeric_limits<double>::quiet_NaN()));
  assert(wl==20&&wr==-5);
 }
 // Seeded randomized conservation and no-crossing checks.
 {
  std::uint64_t state=0x4d54424c534431ull;
  auto sample=[&](){state^=state<<13;state^=state>>7;state^=state<<17;return
    (static_cast<double>(state>>11)/9007199254740992.0)*200.0-100.0;};
  for(int i=0;i<10000;++i){
   const double il=0.1+std::abs(sample()),ir=0.1+std::abs(sample());
   double wl=sample(),wr=sample();
   const double momentum=il*wl+ir*wr;
   const double old_delta=wr-wl;
   assert(step_viscous_lsd(wl,wr,il,ir,std::abs(sample()),0.001+std::abs(sample())*.1));
   assert(near(il*wl+ir*wr,momentum,2e-11));
   assert(std::abs(wr-wl)<=std::abs(old_delta)+1e-10);
   if(old_delta>0)assert(wr>=wl-1e-10);else if(old_delta<0)assert(wl>=wr-1e-10);
  }
 }

}
