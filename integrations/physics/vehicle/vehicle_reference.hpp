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
struct DifferentialState { double left_omega=0.0, right_omega=0.0; };
// Exact viscous-LSD relaxation for two wheels with equal-and-opposite axle torque.
// Conserves angular momentum and avoids explicit-Euler overshoot for large dt.
inline bool step_viscous_lsd(double& left_omega,double& right_omega,
                             double left_inertia,double right_inertia,
                             double locking_coefficient,double dt) noexcept {
 if(!std::isfinite(left_omega)||!std::isfinite(right_omega)||
    !std::isfinite(left_inertia)||left_inertia<=0.0||
    !std::isfinite(right_inertia)||right_inertia<=0.0||
    !finite_nonnegative(locking_coefficient)||!std::isfinite(dt)||dt<0.0)return false;
 const double inertia_sum=left_inertia+right_inertia;
 const double angular_momentum=left_inertia*left_omega+right_inertia*right_omega;
 const double relative=left_omega-right_omega;
 if(!std::isfinite(inertia_sum)||!std::isfinite(angular_momentum)||!std::isfinite(relative))return false;
 const double inverse_sum=1.0/left_inertia+1.0/right_inertia;
 const double rate=locking_coefficient*inverse_sum;
 const double exponent=rate*dt;
 if(std::isnan(exponent))return false;
 const double decay=std::isinf(exponent)?0.0:std::exp(-exponent);
 const double mean=angular_momentum/inertia_sum;
 const double next_relative=relative*decay;
 const double next_left=mean+(right_inertia/inertia_sum)*next_relative;
 const double next_right=mean-(left_inertia/inertia_sum)*next_relative;
 if(!std::isfinite(next_left)||!std::isfinite(next_right))return false;
 left_omega=next_left;right_omega=next_right;
 return true;
}
struct AntiRollParameters { double stiffness=18000.0, damping=1200.0, rest_travel_difference=0.0; };
struct AntiRollResult { double left_force=0.0, right_force=0.0; };
// Scalar axle-axis anti-roll pair. Forces are equal and opposite, so the
// internal bar cannot add net vertical momentum to the vehicle.
inline AntiRollResult anti_roll_pair(const AntiRollParameters& p,
                                     double left_travel,double right_travel,
                                     double left_travel_rate,double right_travel_rate) noexcept {
 const double bad=std::numeric_limits<double>::quiet_NaN();
 if(!finite_nonnegative(p.stiffness)||!finite_nonnegative(p.damping)||
    !std::isfinite(p.rest_travel_difference)||!std::isfinite(left_travel)||
    !std::isfinite(right_travel)||!std::isfinite(left_travel_rate)||
    !std::isfinite(right_travel_rate))return {bad,bad};
 const double displacement=(left_travel-right_travel)-p.rest_travel_difference;
 const double rate=left_travel_rate-right_travel_rate;
 const double force=p.stiffness*displacement+p.damping*rate;
 if(!std::isfinite(force))return {bad,bad};
 return {-force,force};
}
struct CenterDifferentialInput {
 double front_left_omega=0.0,front_right_omega=0.0;
 double rear_left_omega=0.0,rear_right_omega=0.0;
 double locking_coefficient=0.0,maximum_transfer_torque=0.0,dt=0.0;
};
struct CenterDifferentialOutput {
 double front_axle_delta=0.0,rear_axle_delta=0.0,transferred_torque=0.0;
};
// Viscous center coupling transfers torque toward the slower axle.
// Equal/opposite axle deltas conserve total driveline torque.
inline bool apply_center_differential(const CenterDifferentialInput& in,
                                      CenterDifferentialOutput& out) noexcept {
 const double values[]={in.front_left_omega,in.front_right_omega,in.rear_left_omega,
                        in.rear_right_omega,in.locking_coefficient,
                        in.maximum_transfer_torque,in.dt};
 for(double v:values)if(!std::isfinite(v))return false;
 if(in.locking_coefficient<0.0||in.maximum_transfer_torque<0.0||in.dt<0.0)return false;
 const double front_mean=(in.front_left_omega+in.front_right_omega)*0.5;
 const double rear_mean=(in.rear_left_omega+in.rear_right_omega)*0.5;
 const double raw=in.locking_coefficient*(rear_mean-front_mean)*in.dt;
 if(!std::isfinite(front_mean)||!std::isfinite(rear_mean)||!std::isfinite(raw))return false;
 const double transfer=std::clamp(raw,-in.maximum_transfer_torque,in.maximum_transfer_torque);
 out={transfer,-transfer,transfer};
 return true;
}
struct WheelControlParameters {
 double wheel_radius=0.33;
 double minimum_reference_speed=2.0;
 double abs_slip_start=0.12,abs_slip_full=0.25;
 double tcs_slip_start=0.08,tcs_slip_full=0.18;
};
struct WheelControlInput {
 double vehicle_longitudinal_speed=0.0;
 double wheel_omega=0.0;
 bool braking=false,driving=false;
};
struct WheelControlOutput {
 double longitudinal_slip=0.0;
 double brake_scale=1.0;
 double drive_scale=1.0;
};
// Stateless deterministic ABS/TCS supervisory limiter. It scales requested
// brake/drive torque; it does not model hydraulic/electric actuator dynamics.
inline bool evaluate_wheel_controls(const WheelControlParameters& p,
                                    const WheelControlInput& in,
                                    WheelControlOutput& out) noexcept {
 if(!std::isfinite(p.wheel_radius)||p.wheel_radius<=0.0||
    !std::isfinite(p.minimum_reference_speed)||p.minimum_reference_speed<=0.0||
    !std::isfinite(p.abs_slip_start)||p.abs_slip_start<0.0||
    !std::isfinite(p.abs_slip_full)||p.abs_slip_full<=p.abs_slip_start||
    !std::isfinite(p.tcs_slip_start)||p.tcs_slip_start<0.0||
    !std::isfinite(p.tcs_slip_full)||p.tcs_slip_full<=p.tcs_slip_start||
    !std::isfinite(in.vehicle_longitudinal_speed)||!std::isfinite(in.wheel_omega))return false;
 const double wheel_speed=in.wheel_omega*p.wheel_radius;
 const double reference=std::max(std::abs(in.vehicle_longitudinal_speed),p.minimum_reference_speed);
 const double direction=(std::abs(in.vehicle_longitudinal_speed)>p.minimum_reference_speed)
     ? std::copysign(1.0,in.vehicle_longitudinal_speed)
     : (std::abs(wheel_speed)>p.minimum_reference_speed
         ? std::copysign(1.0,wheel_speed) : 1.0);
 const double slip=(wheel_speed-in.vehicle_longitudinal_speed)*direction/reference;
 if(!std::isfinite(wheel_speed)||!std::isfinite(reference)||!std::isfinite(slip))return false;
 const auto ramp=[](double value,double start,double full) noexcept {
  return std::clamp((value-start)/(full-start),0.0,1.0);
 };
 WheelControlOutput next;
 next.longitudinal_slip=slip;
 if(in.braking)next.brake_scale=1.0-ramp(-slip,p.abs_slip_start,p.abs_slip_full);
 if(in.driving)next.drive_scale=1.0-ramp(slip,p.tcs_slip_start,p.tcs_slip_full);
 out=next;
 return true;
}
inline SuspensionResult suspension_force(const SuspensionParameters& p,double length,double relative_speed) noexcept;
struct FourCornerSuspensionParameters {
 SuspensionParameters front_left{},front_right{},rear_left{},rear_right{};
 AntiRollParameters front_anti_roll{},rear_anti_roll{};
};
struct FourCornerSuspensionInput {
 // Positive travel means compression from static rest length; positive rate
 // means compression is increasing.
 double front_left_travel=0.0,front_right_travel=0.0;
 double rear_left_travel=0.0,rear_right_travel=0.0;
 double front_left_rate=0.0,front_right_rate=0.0;
 double rear_left_rate=0.0,rear_right_rate=0.0;
};
struct FourCornerSuspensionOutput {
 double front_left_force=0.0,front_right_force=0.0;
 double rear_left_force=0.0,rear_right_force=0.0;
};
// Reduced four-corner vertical reference: positive force acts upward on chassis.
// Spring/damper forces oppose compression; each anti-roll pair contributes
// equal-and-opposite internal forces. This is not yet a 3D suspension geometry solver.
inline bool evaluate_four_corner_suspension(const FourCornerSuspensionParameters& p,
                                             const FourCornerSuspensionInput& in,
                                             FourCornerSuspensionOutput& out) noexcept {
 const double values[]={in.front_left_travel,in.front_right_travel,in.rear_left_travel,in.rear_right_travel,
                        in.front_left_rate,in.front_right_rate,in.rear_left_rate,in.rear_right_rate};
 for(double v:values)if(!std::isfinite(v))return false;
 const auto fl=suspension_force(p.front_left,p.front_left.rest_length+in.front_left_travel,in.front_left_rate);
 const auto fr=suspension_force(p.front_right,p.front_right.rest_length+in.front_right_travel,in.front_right_rate);
 const auto rl=suspension_force(p.rear_left,p.rear_left.rest_length+in.rear_left_travel,in.rear_left_rate);
 const auto rr=suspension_force(p.rear_right,p.rear_right.rest_length+in.rear_right_travel,in.rear_right_rate);
 if(!std::isfinite(fl.force_magnitude)||!std::isfinite(fr.force_magnitude)||
    !std::isfinite(rl.force_magnitude)||!std::isfinite(rr.force_magnitude))return false;
 const auto front=anti_roll_pair(p.front_anti_roll,in.front_left_travel,in.front_right_travel,
                                 in.front_left_rate,in.front_right_rate);
 const auto rear=anti_roll_pair(p.rear_anti_roll,in.rear_left_travel,in.rear_right_travel,
                                in.rear_left_rate,in.rear_right_rate);
 if(!std::isfinite(front.left_force)||!std::isfinite(front.right_force)||
    !std::isfinite(rear.left_force)||!std::isfinite(rear.right_force))return false;
 FourCornerSuspensionOutput next{
  fl.force_magnitude+front.left_force,
  fr.force_magnitude+front.right_force,
  rl.force_magnitude+rear.left_force,
  rr.force_magnitude+rear.right_force
 };
 if(!std::isfinite(next.front_left_force)||!std::isfinite(next.front_right_force)||
    !std::isfinite(next.rear_left_force)||!std::isfinite(next.rear_right_force))return false;
 out=next;
 return true;
}
inline SuspensionResult suspension_force(const SuspensionParameters& p,double length,double relative_speed) noexcept {
 if(!finite_nonnegative(p.stiffness)||!finite_nonnegative(p.damping)||
    !finite_nonnegative(p.rest_length)||!finite_nonnegative(length)||!std::isfinite(relative_speed))
  return {std::numeric_limits<double>::quiet_NaN()};
 const double force=p.stiffness*(length-p.rest_length)+p.damping*relative_speed;
 return {std::isfinite(force)?force:std::numeric_limits<double>::quiet_NaN()};
}
} // namespace mtb::vehicle::reference
