#pragma once
#include <algorithm>
#include <cmath>
#include <limits>

namespace mtb::vehicle::reference {
struct TireParameters {
    double B=10.0, C=1.9, D=1.0, E=0.97;
    double relaxation_length=0.5;
};
struct TireForce { double longitudinal=0.0, lateral=0.0; };
struct SuspensionParameters { double stiffness=35000.0, damping=3500.0, rest_length=0.30; };
struct SuspensionResult { double force_magnitude=0.0; };
inline bool finite_nonnegative(double x) noexcept { return std::isfinite(x)&&x>=0.0; }
inline bool valid_tire_parameters(const TireParameters& p) noexcept {
 return finite_nonnegative(p.B)&&std::isfinite(p.C)&&p.C>0.0&&p.C<=4.0&&
        finite_nonnegative(p.D)&&std::isfinite(p.E)&&std::abs(p.E)<=2.0&&
        std::isfinite(p.relaxation_length)&&p.relaxation_length>0.0;
}
inline double pacejka_magic(double slip,double B,double C,double D,double E) noexcept {
 if(!std::isfinite(slip)||!finite_nonnegative(B)||!std::isfinite(C)||C<=0.0||C>4.0||
    !finite_nonnegative(D)||!std::isfinite(E)||std::abs(E)>2.0)
  return std::numeric_limits<double>::quiet_NaN();
 const double bx=B*slip;
 if(!std::isfinite(bx))return std::numeric_limits<double>::quiet_NaN();
 const double inner=bx-E*(bx-std::atan(bx));
 const double result=D*std::sin(C*std::atan(inner));
 return std::isfinite(result)?result:std::numeric_limits<double>::quiet_NaN();
}
inline TireForce combined_slip_force(double kappa,double alpha,const TireParameters& p,
                                     double normal_load,double mu) noexcept {
 const double bad=std::numeric_limits<double>::quiet_NaN();
 if(!valid_tire_parameters(p)||!finite_nonnegative(normal_load)||!finite_nonnegative(mu))
  return {bad,bad};
 const double peak=mu*normal_load;
 if(!std::isfinite(peak))return {bad,bad};
 double fx=pacejka_magic(kappa,p.B,p.C,peak,p.E);
 double fy=pacejka_magic(alpha,p.B*0.92,p.C,peak,p.E);
 if(!std::isfinite(fx)||!std::isfinite(fy))return {bad,bad};
 const double magnitude=std::hypot(fx,fy);
 if(!std::isfinite(magnitude))return {bad,bad};
 if(magnitude>peak&&magnitude>0.0){const double scale=peak/magnitude;fx*=scale;fy*=scale;}
 return {fx,fy};
}
// Exact constant-speed solution of sigma*ds/dt + speed*s = speed*target.
inline double relax_slip(double current,double target,double speed,double relaxation_length,double dt) noexcept {
 if(!std::isfinite(current)||!std::isfinite(target)||!finite_nonnegative(speed)||
    !std::isfinite(relaxation_length)||relaxation_length<=0.0||!std::isfinite(dt)||dt<0.0)
  return std::numeric_limits<double>::quiet_NaN();
 const double exponent=-(speed/relaxation_length)*dt;
 if(!std::isfinite(exponent))return target;
 const double fraction=-std::expm1(exponent);
 const double result=current+(target-current)*fraction;
 return std::isfinite(result)?result:std::numeric_limits<double>::quiet_NaN();
}
inline SuspensionResult suspension_force(const SuspensionParameters& p,double length,double relative_speed) noexcept {
 if(!finite_nonnegative(p.stiffness)||!finite_nonnegative(p.damping)||
    !finite_nonnegative(p.rest_length)||!finite_nonnegative(length)||!std::isfinite(relative_speed))
  return {std::numeric_limits<double>::quiet_NaN()};
 const double force=p.stiffness*(length-p.rest_length)+p.damping*relative_speed;
 return {std::isfinite(force)?force:std::numeric_limits<double>::quiet_NaN()};
}
} // namespace mtb::vehicle::reference
