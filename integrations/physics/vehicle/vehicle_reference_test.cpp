#include "vehicle_reference.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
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
}
