#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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
struct WheelRotationInput {
 double omega=0.0,inertia=1.0,drive_torque=0.0,brake_torque=0.0;
 double tire_reaction_torque=0.0,differential_torque=0.0,dt=0.0;
};
struct WheelRotationOutput { double omega=0.0,net_axle_torque=0.0; };
// Semi-implicit wheel-spin update. Brake torque opposes the post-drive spin
// and is clamped at zero, so braking cannot numerically reverse wheel rotation.
inline bool step_wheel_rotation(const WheelRotationInput& in,WheelRotationOutput& out) noexcept {
 if(!std::isfinite(in.omega)||!std::isfinite(in.inertia)||in.inertia<=0.0||
    !std::isfinite(in.drive_torque)||!finite_nonnegative(in.brake_torque)||
    !std::isfinite(in.tire_reaction_torque)||!std::isfinite(in.differential_torque)||
    !std::isfinite(in.dt)||in.dt<0.0)return false;
 const double axle=in.drive_torque+in.differential_torque-in.tire_reaction_torque;
 if(!std::isfinite(axle))return false;
 const double driven=in.omega+(axle/in.inertia)*in.dt;
 if(!std::isfinite(driven))return false;
 const double brake_delta=(in.brake_torque/in.inertia)*in.dt;
 if(!std::isfinite(brake_delta))return false;
 double next=driven;
 if(driven>0.0)next=std::max(0.0,driven-brake_delta);
 else if(driven<0.0)next=std::min(0.0,driven+brake_delta);
 if(!std::isfinite(next))return false;
 out={next,axle};
 return true;
}
enum class DriveLayout { FrontWheelDrive, RearWheelDrive, AllWheelDrive };
struct DrivetrainInput {
 double input_torque=0.0;
 double front_axle_fraction=0.5; // Used only by AWD; FWD=1, RWD=0.
 double front_left_fraction=0.5; // Torque split within each driven axle.
 double rear_left_fraction=0.5;
};
struct WheelDriveTorques {
 double front_left=0.0,front_right=0.0,rear_left=0.0,rear_right=0.0;
 double front_axle=0.0,rear_axle=0.0;
};
// Open-differential baseline torque distribution. AWD axle split is an explicit
// input; viscous LSD torque-vector corrections are applied separately.
inline bool distribute_drive_torque(DriveLayout layout,const DrivetrainInput& in,
                                    WheelDriveTorques& out) noexcept {
 if(!std::isfinite(in.input_torque)||
    !std::isfinite(in.front_axle_fraction)||in.front_axle_fraction<0.0||in.front_axle_fraction>1.0||
    !std::isfinite(in.front_left_fraction)||in.front_left_fraction<0.0||in.front_left_fraction>1.0||
    !std::isfinite(in.rear_left_fraction)||in.rear_left_fraction<0.0||in.rear_left_fraction>1.0)
  return false;
 double front_fraction=0.0;
 switch(layout){
  case DriveLayout::FrontWheelDrive:front_fraction=1.0;break;
  case DriveLayout::RearWheelDrive:front_fraction=0.0;break;
  case DriveLayout::AllWheelDrive:front_fraction=in.front_axle_fraction;break;
  default:return false;
 }
 const double front=in.input_torque*front_fraction;
 const double rear=in.input_torque-front;
 WheelDriveTorques next;
 next.front_axle=front;next.rear_axle=rear;
 next.front_left=front*in.front_left_fraction;
 next.front_right=front-next.front_left;
 next.rear_left=rear*in.rear_left_fraction;
 next.rear_right=rear-next.rear_left;
 const double values[]={next.front_axle,next.rear_axle,next.front_left,next.front_right,next.rear_left,next.rear_right};
 for(double v:values)if(!std::isfinite(v))return false;
 out=next;
 return true;
}
struct EngineTorquePoint { double rpm=0.0, torque_nm=0.0; };
struct EngineMapParameters {
 double idle_rpm=800.0, redline_rpm=6500.0, rev_limit_rpm=6800.0;
 double gear_ratio=1.0, final_drive_ratio=1.0, driveline_efficiency=0.90;
};
struct EngineOutput {
 double engine_rpm=0.0, engine_torque_nm=0.0, axle_torque_nm=0.0;
 bool rev_limiter_active=false;
};
// Piecewise-linear engine torque map. The caller supplies calibrated samples;
// no synthetic engine curve is assumed. Above redline torque is cut to zero.
template<std::size_t N>
inline bool evaluate_engine_map(const std::array<EngineTorquePoint,N>& curve,
                                const EngineMapParameters& p,double wheel_omega,
                                double throttle,EngineOutput& out) noexcept {
 if(N<2||!std::isfinite(p.idle_rpm)||p.idle_rpm<0.0||
    !std::isfinite(p.redline_rpm)||p.redline_rpm<=p.idle_rpm||
    !std::isfinite(p.rev_limit_rpm)||p.rev_limit_rpm<p.redline_rpm||
    !std::isfinite(p.gear_ratio)||p.gear_ratio<=0.0||
    !std::isfinite(p.final_drive_ratio)||p.final_drive_ratio<=0.0||
    !std::isfinite(p.driveline_efficiency)||p.driveline_efficiency<0.0||p.driveline_efficiency>1.0||
    !std::isfinite(wheel_omega)||!std::isfinite(throttle)||throttle<0.0||throttle>1.0)return false;
 for(std::size_t i=0;i<N;++i){
  if(!std::isfinite(curve[i].rpm)||curve[i].rpm<0.0||
     !finite_nonnegative(curve[i].torque_nm)||
     (i>0&&curve[i].rpm<=curve[i-1].rpm))return false;
 }
 const double ratio=p.gear_ratio*p.final_drive_ratio;
 const double rpm=std::abs(wheel_omega)*ratio*(60.0/(2.0*3.1415926535897932384626433832795));
 if(!std::isfinite(rpm))return false;
 EngineOutput next{};next.engine_rpm=rpm;
 if(rpm>=p.rev_limit_rpm){next.rev_limiter_active=true;out=next;return true;}
 if(rpm<p.idle_rpm||rpm>p.redline_rpm){out=next;return true;}
 double torque=0.0;
 if(rpm<=curve.front().rpm)torque=curve.front().torque_nm;
 else if(rpm>=curve.back().rpm)torque=curve.back().torque_nm;
 else {
  for(std::size_t i=1;i<N;++i)if(rpm<=curve[i].rpm){
   const double f=(rpm-curve[i-1].rpm)/(curve[i].rpm-curve[i-1].rpm);
   torque=curve[i-1].torque_nm+(curve[i].torque_nm-curve[i-1].torque_nm)*f;
   break;
  }
 }
 next.engine_torque_nm=torque*throttle;
 next.axle_torque_nm=next.engine_torque_nm*ratio*p.driveline_efficiency;
 if(!std::isfinite(next.engine_torque_nm)||!std::isfinite(next.axle_torque_nm))return false;
 out=next;
 return true;
}
struct WheelAssistParameters {
 double abs_slip_threshold=0.18;
 double traction_slip_threshold=0.16;
 double hysteresis=0.025;
 double modulation_band=0.35;
 double minimum_scale=0.15;
};
struct WheelAssistState {
 bool abs_active=false, traction_active=false;
 double abs_scale=1.0, traction_scale=1.0;
};
struct WheelAssistInput {
 double longitudinal_slip=0.0;
 double requested_brake_torque=0.0;
 double requested_drive_torque=0.0;
};
// Slip convention: positive = driven wheel spin; negative = braking lock.
// This bounded per-wheel supervisory controller scales requested torques;
// it is not a hydraulic ABS pressure model or a full vehicle stability controller.
inline bool step_wheel_assist(const WheelAssistParameters& p,const WheelAssistInput& in,
                              WheelAssistState& state) noexcept {
 if(!std::isfinite(p.abs_slip_threshold)||p.abs_slip_threshold<=0.0||
    !std::isfinite(p.traction_slip_threshold)||p.traction_slip_threshold<=0.0||
    !finite_nonnegative(p.hysteresis)||p.hysteresis>=p.abs_slip_threshold||
    p.hysteresis>=p.traction_slip_threshold||
    !std::isfinite(p.modulation_band)||p.modulation_band<=0.0||
    !std::isfinite(p.minimum_scale)||p.minimum_scale<0.0||p.minimum_scale>1.0||
    !std::isfinite(in.longitudinal_slip)||
    !finite_nonnegative(in.requested_brake_torque)||
    !finite_nonnegative(in.requested_drive_torque)||
    !std::isfinite(state.abs_scale)||state.abs_scale<0.0||state.abs_scale>1.0||
    !std::isfinite(state.traction_scale)||state.traction_scale<0.0||state.traction_scale>1.0)
  return false;
 WheelAssistState next=state;
 if(in.requested_brake_torque<=0.0)next.abs_active=false;
 else if(in.longitudinal_slip<=-p.abs_slip_threshold)next.abs_active=true;
 else if(in.longitudinal_slip>=-(p.abs_slip_threshold-p.hysteresis))next.abs_active=false;
 if(in.requested_drive_torque<=0.0)next.traction_active=false;
 else if(in.longitudinal_slip>=p.traction_slip_threshold)next.traction_active=true;
 else if(in.longitudinal_slip<=p.traction_slip_threshold-p.hysteresis)next.traction_active=false;
 next.abs_scale=1.0;
 if(next.abs_active){
  const double excess=(-in.longitudinal_slip-p.abs_slip_threshold)/p.modulation_band;
  next.abs_scale=std::clamp(1.0-excess,p.minimum_scale,1.0);
 }
 next.traction_scale=1.0;
 if(next.traction_active){
  const double excess=(in.longitudinal_slip-p.traction_slip_threshold)/p.modulation_band;
  next.traction_scale=std::clamp(1.0-excess,p.minimum_scale,1.0);
 }
 state=next;
 return true;
}
struct TorqueVectoringOutput {
 double left_wheel_torque=0.0,right_wheel_torque=0.0;
 double achieved_yaw_moment=0.0;
 bool saturated=false;
};
// Positive yaw moment means right wheel longitudinal force exceeds left.
// Wheel torques are split about the axle mean; saturation preserves total axle
// torque while limiting the requested left/right difference.
inline bool split_axle_torque_for_yaw(double axle_torque,double desired_yaw_moment,
                                      double wheel_radius,double track_width,
                                      double max_abs_wheel_torque,
                                      TorqueVectoringOutput& out) noexcept {
 if(!std::isfinite(axle_torque)||!std::isfinite(desired_yaw_moment)||
    !std::isfinite(wheel_radius)||wheel_radius<=0.0||
    !std::isfinite(track_width)||track_width<=0.0||
    !std::isfinite(max_abs_wheel_torque)||max_abs_wheel_torque<0.0)return false;
 const double half=axle_torque*.5;
 if(!std::isfinite(half)||std::abs(half)>max_abs_wheel_torque)return false;
 const double desired_difference=desired_yaw_moment*(2.0*wheel_radius/track_width);
 if(!std::isfinite(desired_difference))return false;
 const double max_difference=2.0*(max_abs_wheel_torque-std::abs(half));
 const double actual_difference=std::clamp(desired_difference,-max_difference,max_difference);
 const double left=half-actual_difference*.5;
 const double right=half+actual_difference*.5;
 const double yaw=actual_difference*track_width/(2.0*wheel_radius);
 if(!std::isfinite(left)||!std::isfinite(right)||!std::isfinite(yaw))return false;
 out={left,right,yaw,actual_difference!=desired_difference};
 return true;
}
struct HeightfieldView {
 const double* heights=nullptr;
 std::size_t columns=0,rows=0;
 double origin_x=0.0,origin_z=0.0,spacing_x=1.0,spacing_z=1.0;
};
struct TerrainSample {
 double height=0.0;
 double normal_x=0.0,normal_y=1.0,normal_z=0.0;
};
// Bilinear heightfield sample with analytic cell derivatives. Coordinates outside
// the finite grid are rejected; callers handle wheel overhang/contact policy.
inline bool sample_heightfield(const HeightfieldView& field,double x,double z,
                               TerrainSample& out) noexcept {
 if(!field.heights||field.columns<2||field.rows<2||
    field.columns>std::numeric_limits<std::size_t>::max()/field.rows||
    !std::isfinite(field.origin_x)||!std::isfinite(field.origin_z)||
    !std::isfinite(field.spacing_x)||field.spacing_x<=0.0||
    !std::isfinite(field.spacing_z)||field.spacing_z<=0.0||
    !std::isfinite(x)||!std::isfinite(z))return false;
 const double gx=(x-field.origin_x)/field.spacing_x;
 const double gz=(z-field.origin_z)/field.spacing_z;
 if(!std::isfinite(gx)||!std::isfinite(gz)||gx<0.0||gz<0.0||
    gx>static_cast<double>(field.columns-1)||gz>static_cast<double>(field.rows-1))return false;
 const std::size_t ix=std::min(static_cast<std::size_t>(gx),field.columns-2);
 const std::size_t iz=std::min(static_cast<std::size_t>(gz),field.rows-2);
 const double tx=gx-static_cast<double>(ix),tz=gz-static_cast<double>(iz);
 const std::size_t i00=iz*field.columns+ix,i10=i00+1;
 const std::size_t i01=i00+field.columns,i11=i01+1;
 const double h00=field.heights[i00],h10=field.heights[i10];
 const double h01=field.heights[i01],h11=field.heights[i11];
 if(!std::isfinite(h00)||!std::isfinite(h10)||!std::isfinite(h01)||!std::isfinite(h11))return false;
 const double h0=h00+(h10-h00)*tx,h1=h01+(h11-h01)*tx;
 const double height=h0+(h1-h0)*tz;
 const double dx=((h10-h00)*(1.0-tz)+(h11-h01)*tz)/field.spacing_x;
 const double dz=((h01-h00)*(1.0-tx)+(h11-h10)*tx)/field.spacing_z;
 double nx=-dx,ny=1.0,nz=-dz;
 const double norm=std::hypot(std::hypot(nx,ny),nz);
 if(!std::isfinite(height)||!std::isfinite(dx)||!std::isfinite(dz)||
    !std::isfinite(norm)||norm<=0.0)return false;
 TerrainSample next{height,nx/norm,ny/norm,nz/norm};
 out=next;
 return true;
}
struct WheelTerrainContactInput {
 double center_x=0.0,center_y=0.0,center_z=0.0;
 double wheel_radius=0.33;
 double vertical_compression_rate=0.0;
 double suspension_stiffness=35000.0,suspension_damping=3500.0;
};
struct WheelTerrainContactOutput {
 bool contact=false;
 double penetration=0.0,normal_load=0.0;
 double normal_x=0.0,normal_y=1.0,normal_z=0.0;
};
// Vertical wheel-vs-heightfield contact reference. Positive compression rate
// increases normal load; non-contact returns a valid zero-load result.
inline bool evaluate_wheel_heightfield_contact(const HeightfieldView& field,
                                               const WheelTerrainContactInput& in,
                                               WheelTerrainContactOutput& out) noexcept {
 const double values[]={in.center_x,in.center_y,in.center_z,in.wheel_radius,
  in.vertical_compression_rate,in.suspension_stiffness,in.suspension_damping};
 for(double v:values)if(!std::isfinite(v))return false;
 if(in.wheel_radius<=0.0||in.suspension_stiffness<0.0||in.suspension_damping<0.0)return false;
 TerrainSample terrain;
 if(!sample_heightfield(field,in.center_x,in.center_z,terrain))return false;
 const double penetration=terrain.height-(in.center_y-in.wheel_radius);
 if(!std::isfinite(penetration))return false;
 WheelTerrainContactOutput next;
 next.penetration=std::max(0.0,penetration);
 next.contact=penetration>0.0;
 next.normal_x=terrain.normal_x;next.normal_y=terrain.normal_y;next.normal_z=terrain.normal_z;
 if(next.contact){
  const double load=in.suspension_stiffness*next.penetration+
                    in.suspension_damping*in.vertical_compression_rate;
  if(!std::isfinite(load))return false;
  next.normal_load=std::max(0.0,load);
 }
 out=next;
 return true;
}
struct TerrainTireForceInput {
 double normal_x=0.0,normal_y=1.0,normal_z=0.0;
 double forward_x=0.0,forward_y=0.0,forward_z=1.0;
 double requested_longitudinal=0.0,requested_lateral=0.0;
 double normal_load=0.0,friction_coefficient=0.0;
};
struct TerrainTireForceOutput {
 double force_x=0.0,force_y=0.0,force_z=0.0;
 double longitudinal=0.0,lateral=0.0,friction_scale=1.0;
};
// Projects vehicle-forward onto the sampled terrain tangent plane, constructs
// an orthonormal lateral axis, then clamps combined tire force to mu * normal load.
inline bool resolve_terrain_tire_force(const TerrainTireForceInput& in,
                                       TerrainTireForceOutput& out) noexcept {
 const double values[]={in.normal_x,in.normal_y,in.normal_z,in.forward_x,in.forward_y,in.forward_z,
  in.requested_longitudinal,in.requested_lateral,in.normal_load,in.friction_coefficient};
 for(double v:values)if(!std::isfinite(v))return false;
 if(in.normal_load<0.0||in.friction_coefficient<0.0)return false;
 const double nn=std::hypot(std::hypot(in.normal_x,in.normal_y),in.normal_z);
 if(!std::isfinite(nn)||nn<=0.0)return false;
 const double nx=in.normal_x/nn,ny=in.normal_y/nn,nz=in.normal_z/nn;
 const double projection=in.forward_x*nx+in.forward_y*ny+in.forward_z*nz;
 double fx=in.forward_x-projection*nx,fy=in.forward_y-projection*ny,fz=in.forward_z-projection*nz;
 const double fn=std::hypot(std::hypot(fx,fy),fz);
 if(!std::isfinite(fn)||fn<=1e-12)return false;
 fx/=fn;fy/=fn;fz/=fn;
 // Lateral basis = normal cross forward.
 double lx=ny*fz-nz*fy,ly=nz*fx-nx*fz,lz=nx*fy-ny*fx;
 const double ln=std::hypot(std::hypot(lx,ly),lz);
 if(!std::isfinite(ln)||ln<=0.0)return false;
 lx/=ln;ly/=ln;lz/=ln;
 double longitudinal=in.requested_longitudinal,lateral=in.requested_lateral;
 const double requested=std::hypot(longitudinal,lateral);
 const double capacity=in.normal_load*in.friction_coefficient;
 if(!std::isfinite(requested)||!std::isfinite(capacity))return false;
 double scale=1.0;
 if(requested>capacity&&requested>0.0)scale=capacity/requested;
 longitudinal*=scale;lateral*=scale;
 TerrainTireForceOutput next;
 next.longitudinal=longitudinal;next.lateral=lateral;next.friction_scale=scale;
 next.force_x=fx*longitudinal+lx*lateral;
 next.force_y=fy*longitudinal+ly*lateral;
 next.force_z=fz*longitudinal+lz*lateral;
 if(!std::isfinite(next.force_x)||!std::isfinite(next.force_y)||!std::isfinite(next.force_z))return false;
 out=next;
 return true;
}
struct ContactWrenchInput {
 double force_x=0.0,force_y=0.0,force_z=0.0;
 double contact_x=0.0,contact_y=0.0,contact_z=0.0;
 double center_x=0.0,center_y=0.0,center_z=0.0;
};
struct ContactWrenchOutput {
 double force_x=0.0,force_y=0.0,force_z=0.0;
 double torque_x=0.0,torque_y=0.0,torque_z=0.0;
};
// Converts a terrain contact force into a chassis wrench using tau = r cross F.
inline bool compute_contact_wrench(const ContactWrenchInput& in,
                                   ContactWrenchOutput& out) noexcept {
 const double v[]={in.force_x,in.force_y,in.force_z,in.contact_x,in.contact_y,in.contact_z,
                   in.center_x,in.center_y,in.center_z};
 for(double x:v)if(!std::isfinite(x))return false;
 const double rx=in.contact_x-in.center_x,ry=in.contact_y-in.center_y,rz=in.contact_z-in.center_z;
 ContactWrenchOutput next;
 next.force_x=in.force_x;next.force_y=in.force_y;next.force_z=in.force_z;
 next.torque_x=ry*in.force_z-rz*in.force_y;
 next.torque_y=rz*in.force_x-rx*in.force_z;
 next.torque_z=rx*in.force_y-ry*in.force_x;
 const double result[]={next.torque_x,next.torque_y,next.torque_z};
 for(double x:result)if(!std::isfinite(x))return false;
 out=next;
 return true;
}
struct ChassisRigidBodyState {
 double x=0.0,y=0.0,z=0.0;
 double vx=0.0,vy=0.0,vz=0.0;
 double qx=0.0,qy=0.0,qz=0.0,qw=1.0;
 // Angular velocity in the chassis/body frame.
 double wx=0.0,wy=0.0,wz=0.0;
};
struct ChassisRigidBodyParameters {
 double mass=1500.0;
 double inertia_x=500.0,inertia_y=1200.0,inertia_z=1400.0;
 // Symmetric products of inertia in body coordinates.
 double inertia_xy=0.0,inertia_xz=0.0,inertia_yz=0.0;
 double gravity_x=0.0,gravity_y=-9.80665,gravity_z=0.0;
};
struct ChassisVector3 { double x=0.0,y=0.0,z=0.0; };
inline ChassisVector3 chassis_cross(ChassisVector3 a,ChassisVector3 b) noexcept {
 return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline ChassisVector3 chassis_rotate(ChassisVector3 v,double qx,double qy,double qz,double qw) noexcept {
 const ChassisVector3 q{qx,qy,qz};
 const ChassisVector3 t=chassis_cross(q,v);
 const ChassisVector3 twice{2*t.x,2*t.y,2*t.z};
 const ChassisVector3 c=chassis_cross(q,twice);
 return {v.x+qw*twice.x+c.x,v.y+qw*twice.y+c.y,v.z+qw*twice.z+c.z};
}
// Semi-implicit 6-DOF rigid-body reference with diagonal BODY-frame inertia,
// body-frame angular velocity and gyroscopic term omega x (I*omega).
// Contact wrench is world-frame. Full products of inertia are not modelled.
// Invalid/overflowing steps are atomic.
inline bool integrate_chassis_rigid_body(ChassisRigidBodyState& state,
                                         const ChassisRigidBodyParameters& p,
                                         const ContactWrenchOutput& wrench,
                                         double dt) noexcept {
 const double values[]={state.x,state.y,state.z,state.vx,state.vy,state.vz,
  state.qx,state.qy,state.qz,state.qw,state.wx,state.wy,state.wz,
  p.mass,p.inertia_x,p.inertia_y,p.inertia_z,p.inertia_xy,p.inertia_xz,p.inertia_yz,
  p.gravity_x,p.gravity_y,p.gravity_z,wrench.force_x,wrench.force_y,wrench.force_z,
  wrench.torque_x,wrench.torque_y,wrench.torque_z,dt};
 for(double v:values)if(!std::isfinite(v))return false;
 if(p.mass<=0.0||p.inertia_x<=0.0||p.inertia_y<=0.0||p.inertia_z<=0.0||dt<=0.0||dt>0.05)return false;
 const double minor=p.inertia_x*p.inertia_y-p.inertia_xy*p.inertia_xy;
 const double determinant=p.inertia_x*(p.inertia_y*p.inertia_z-p.inertia_yz*p.inertia_yz)
  -p.inertia_xy*(p.inertia_xy*p.inertia_z-p.inertia_xz*p.inertia_yz)
  +p.inertia_xz*(p.inertia_xy*p.inertia_yz-p.inertia_xz*p.inertia_y);
 if(!std::isfinite(minor)||!std::isfinite(determinant)||minor<=0.0||determinant<=0.0)return false;
 const double qnorm=std::hypot(std::hypot(state.qx,state.qy),std::hypot(state.qz,state.qw));
 if(!std::isfinite(qnorm)||qnorm<=1e-12)return false;
 const double qx=state.qx/qnorm,qy=state.qy/qnorm,qz=state.qz/qnorm,qw=state.qw/qnorm;
 ChassisRigidBodyState next=state;
 next.vx+=(wrench.force_x/p.mass+p.gravity_x)*dt;
 next.vy+=(wrench.force_y/p.mass+p.gravity_y)*dt;
 next.vz+=(wrench.force_z/p.mass+p.gravity_z)*dt;
 next.x+=next.vx*dt;next.y+=next.vy*dt;next.z+=next.vz*dt;
 const ChassisVector3 torque_body=chassis_rotate({wrench.torque_x,wrench.torque_y,wrench.torque_z},
                                                  -qx,-qy,-qz,qw);
 const ChassisVector3 omega{state.wx,state.wy,state.wz};
 const ChassisVector3 angular_momentum{
  p.inertia_x*omega.x+p.inertia_xy*omega.y+p.inertia_xz*omega.z,
  p.inertia_xy*omega.x+p.inertia_y*omega.y+p.inertia_yz*omega.z,
  p.inertia_xz*omega.x+p.inertia_yz*omega.y+p.inertia_z*omega.z};
 const ChassisVector3 gyro=chassis_cross(omega,angular_momentum);
 const ChassisVector3 rhs{torque_body.x-gyro.x,torque_body.y-gyro.y,torque_body.z-gyro.z};
 const double inv00=(p.inertia_y*p.inertia_z-p.inertia_yz*p.inertia_yz)/determinant;
 const double inv01=(p.inertia_xz*p.inertia_yz-p.inertia_xy*p.inertia_z)/determinant;
 const double inv02=(p.inertia_xy*p.inertia_yz-p.inertia_xz*p.inertia_y)/determinant;
 const double inv11=(p.inertia_x*p.inertia_z-p.inertia_xz*p.inertia_xz)/determinant;
 const double inv12=(p.inertia_xy*p.inertia_xz-p.inertia_x*p.inertia_yz)/determinant;
 const double inv22=minor/determinant;
 next.wx+=(inv00*rhs.x+inv01*rhs.y+inv02*rhs.z)*dt;
 next.wy+=(inv01*rhs.x+inv11*rhs.y+inv12*rhs.z)*dt;
 next.wz+=(inv02*rhs.x+inv12*rhs.y+inv22*rhs.z)*dt;
 const ChassisVector3 omega_world=chassis_rotate({next.wx,next.wy,next.wz},qx,qy,qz,qw);
 const double half=0.5*dt;
 next.qx=qx+half*( omega_world.x*qw+omega_world.y*qz-omega_world.z*qy);
 next.qy=qy+half*(-omega_world.x*qz+omega_world.y*qw+omega_world.z*qx);
 next.qz=qz+half*( omega_world.x*qy-omega_world.y*qx+omega_world.z*qw);
 next.qw=qw+half*(-omega_world.x*qx-omega_world.y*qy-omega_world.z*qz);
 const double new_norm=std::hypot(std::hypot(next.qx,next.qy),std::hypot(next.qz,next.qw));
 if(!std::isfinite(new_norm)||new_norm<=1e-12)return false;
 next.qx/=new_norm;next.qy/=new_norm;next.qz/=new_norm;next.qw/=new_norm;
 const double final_values[]={next.x,next.y,next.z,next.vx,next.vy,next.vz,
  next.qx,next.qy,next.qz,next.qw,next.wx,next.wy,next.wz};
 for(double v:final_values)if(!std::isfinite(v))return false;
 state=next;
 return true;
}
struct VehicleLoadTransferParameters {
 double mass=1500.0, gravity=9.80665, wheelbase=2.7, cg_height=0.55;
 double front_track=1.6, rear_track=1.6;
 double static_front_fraction=0.55, front_roll_fraction=0.55;
};
struct VehicleAcceleration { double longitudinal=0.0, lateral=0.0; };
// Positive longitudinal acceleration transfers load rearward.
// Positive lateral acceleration transfers load to the left-side (outside) wheels.
// Contact loads are clamped at zero; when a wheel lifts, this quasi-static model
// no longer conserves total normal load and a dynamic chassis/contact solver is required.
struct WheelNormalLoads {
 double front_left=0.0,front_right=0.0,rear_left=0.0,rear_right=0.0;
 double longitudinal_transfer=0.0,lateral_front_transfer=0.0,lateral_rear_transfer=0.0;
 bool wheel_lift=false;
};
inline bool estimate_wheel_normal_loads(const VehicleLoadTransferParameters& p,
                                        const VehicleAcceleration& a,
                                        WheelNormalLoads& out) noexcept {
 if(!finite_nonnegative(p.mass)||p.mass<=0.0||
    !std::isfinite(p.gravity)||p.gravity<=0.0||
    !std::isfinite(p.wheelbase)||p.wheelbase<=0.0||
    !finite_nonnegative(p.cg_height)||
    !std::isfinite(p.front_track)||p.front_track<=0.0||
    !std::isfinite(p.rear_track)||p.rear_track<=0.0||
    !std::isfinite(p.static_front_fraction)||p.static_front_fraction<0.0||p.static_front_fraction>1.0||
    !std::isfinite(p.front_roll_fraction)||p.front_roll_fraction<0.0||p.front_roll_fraction>1.0||
    !std::isfinite(a.longitudinal)||!std::isfinite(a.lateral))return false;
 const double weight=p.mass*p.gravity;
 const double transfer=p.mass*a.longitudinal*p.cg_height/p.wheelbase;
 const double front_base=weight*p.static_front_fraction-transfer;
 const double rear_base=weight*(1.0-p.static_front_fraction)+transfer;
 const double lateral= p.mass*a.lateral*p.cg_height;
 const double front_lat=lateral*p.front_roll_fraction/p.front_track;
 const double rear_lat=lateral*(1.0-p.front_roll_fraction)/p.rear_track;
 if(!std::isfinite(weight)||!std::isfinite(transfer)||!std::isfinite(front_base)||
    !std::isfinite(rear_base)||!std::isfinite(front_lat)||!std::isfinite(rear_lat))return false;
 const double raw[]={front_base*.5+front_lat,front_base*.5-front_lat,
                     rear_base*.5+rear_lat,rear_base*.5-rear_lat};
 for(double x:raw)if(!std::isfinite(x))return false;
 WheelNormalLoads next;
 next.front_left=std::max(0.0,raw[0]);next.front_right=std::max(0.0,raw[1]);
 next.rear_left=std::max(0.0,raw[2]);next.rear_right=std::max(0.0,raw[3]);
 next.longitudinal_transfer=transfer;
 next.lateral_front_transfer=front_lat;next.lateral_rear_transfer=rear_lat;
 next.wheel_lift=raw[0]<0.0||raw[1]<0.0||raw[2]<0.0||raw[3]<0.0;
 out=next;
 return true;
}
struct FourWheelTractionInput {
 double requested_torque=0.0;
 double wheel_radius=0.33;
 std::array<double,4> normal_load{{0.0,0.0,0.0,0.0}};
 std::array<double,4> friction_coefficient{{0.0,0.0,0.0,0.0}};
 std::array<double,4> preferred_share{{0.25,0.25,0.25,0.25}};
};
struct FourWheelTractionOutput {
 std::array<double,4> wheel_torque{{0.0,0.0,0.0,0.0}};
 double requested_torque=0.0,delivered_torque=0.0,unmet_torque=0.0;
};
// Deterministic weighted water-filling allocator. Per-wheel torque capacity is
// mu * normal_load * radius. Unachievable demand is reported, never fabricated.
inline bool allocate_traction_limited_torque(const FourWheelTractionInput& in,
                                             FourWheelTractionOutput& out) noexcept {
 if(!std::isfinite(in.requested_torque)||!std::isfinite(in.wheel_radius)||in.wheel_radius<=0.0)return false;
 std::array<double,4> capacity{},weight{};
 double total_weight=0.0,total_capacity=0.0;
 for(std::size_t i=0;i<4;++i){
  if(!finite_nonnegative(in.normal_load[i])||!finite_nonnegative(in.friction_coefficient[i])||
     !finite_nonnegative(in.preferred_share[i]))return false;
  capacity[i]=in.normal_load[i]*in.friction_coefficient[i]*in.wheel_radius;
  if(!std::isfinite(capacity[i]))return false;
  weight[i]=in.preferred_share[i];
  total_weight+=weight[i];
  if(weight[i]>0.0)total_capacity+=capacity[i];
 }
 if(!std::isfinite(total_weight)||!std::isfinite(total_capacity)||total_weight<=0.0)return false;
 const double demand=std::abs(in.requested_torque);
 const double target=std::min(demand,total_capacity);
 std::array<double,4> allocated{{0.0,0.0,0.0,0.0}};
 std::array<bool,4> active{{weight[0]>0.0,weight[1]>0.0,weight[2]>0.0,weight[3]>0.0}};
 double remaining=target;
 for(int pass=0;pass<4&&remaining>0.0;++pass){
  double active_weight=0.0;
  for(std::size_t i=0;i<4;++i)if(active[i])active_weight+=weight[i];
  if(!std::isfinite(active_weight)||active_weight<=0.0)return false;
  const double round_remaining=remaining;
  std::array<double,4> room{};
  std::array<bool,4> saturate{};
  bool saturated=false;
  for(std::size_t i=0;i<4;++i){
   if(!active[i])continue;
   room[i]=capacity[i]-allocated[i];
   const double proposed=round_remaining*(weight[i]/active_weight);
   if(proposed>=room[i]){saturate[i]=true;saturated=true;}
  }
  if(!saturated){
   for(std::size_t i=0;i<4;++i)if(active[i])
    allocated[i]+=round_remaining*(weight[i]/active_weight);
   remaining=0.0;
  }else{
   double used=0.0;
   for(std::size_t i=0;i<4;++i)if(saturate[i]){
    allocated[i]+=room[i];used+=room[i];active[i]=false;
   }
   remaining=std::max(0.0,round_remaining-used);
   const double residual_tolerance=8.0*std::numeric_limits<double>::epsilon()*(std::max)(1.0,target);
   if(remaining<=residual_tolerance)remaining=0.0;
  }
 }
 double delivered=0.0;
 const double sign=std::signbit(in.requested_torque)?-1.0:1.0;
 FourWheelTractionOutput next;
 for(std::size_t i=0;i<4;++i){next.wheel_torque[i]=sign*allocated[i];delivered+=allocated[i];}
 if(!std::isfinite(delivered))return false;
 next.requested_torque=in.requested_torque;
 next.delivered_torque=sign*delivered;
 next.unmet_torque=in.requested_torque-next.delivered_torque;
 if(!std::isfinite(next.unmet_torque))return false;
 out=next;
 return true;
}
struct AxleTorqueVectoringInput {
 double left_torque=0.0,right_torque=0.0;
 double requested_left_delta=0.0,maximum_left_delta=0.0;
 double left_normal_load=0.0,right_normal_load=0.0;
 double friction_coefficient=0.0,wheel_radius=0.33,track_width=1.6;
};
struct AxleTorqueVectoringOutput {
 double left_torque=0.0,right_torque=0.0;
 double applied_left_delta=0.0,yaw_moment=0.0;
 double unmet_left_delta=0.0;
};
// Applies a bounded left/right torque shift while preserving axle torque sum.
// Wheel torque is limited by mu * normal_load * radius. Positive yaw moment
// follows the convention Mz = track/2 * (F_right - F_left).
inline bool apply_axle_torque_vectoring(const AxleTorqueVectoringInput& in,
                                        AxleTorqueVectoringOutput& out) noexcept {
 const double values[]={in.left_torque,in.right_torque,in.requested_left_delta,
  in.maximum_left_delta,in.left_normal_load,in.right_normal_load,
  in.friction_coefficient,in.wheel_radius,in.track_width};
 for(double v:values)if(!std::isfinite(v))return false;
 if(in.maximum_left_delta<0.0||in.left_normal_load<0.0||in.right_normal_load<0.0||
    in.friction_coefficient<0.0||in.wheel_radius<=0.0||in.track_width<=0.0)return false;
 const double left_cap=in.friction_coefficient*in.left_normal_load*in.wheel_radius;
 const double right_cap=in.friction_coefficient*in.right_normal_load*in.wheel_radius;
 if(!std::isfinite(left_cap)||!std::isfinite(right_cap))return false;
 const double lower=(std::max)({-in.maximum_left_delta,-left_cap-in.left_torque,
                                in.right_torque-right_cap});
 const double upper=(std::min)({ in.maximum_left_delta, left_cap-in.left_torque,
                                in.right_torque+right_cap});
 if(!std::isfinite(lower)||!std::isfinite(upper)||lower>upper)return false;
 const double delta=std::clamp(in.requested_left_delta,lower,upper);
 const double left=in.left_torque+delta,right=in.right_torque-delta;
 const double yaw=(in.track_width/(2.0*in.wheel_radius))*(right-left);
 if(!std::isfinite(left)||!std::isfinite(right)||!std::isfinite(yaw))return false;
 AxleTorqueVectoringOutput next;
 next.left_torque=left;next.right_torque=right;
 next.applied_left_delta=delta;next.yaw_moment=yaw;
 next.unmet_left_delta=in.requested_left_delta-delta;
 if(!std::isfinite(next.unmet_left_delta))return false;
 out=next;
 return true;
}
struct YawStabilityParameters {
 double wheelbase=2.7,track_width=1.6,wheel_radius=0.33;
 double maximum_steer_angle=0.65,maximum_yaw_rate=2.5;
 double yaw_rate_gain=1800.0,yaw_acceleration_gain=250.0;
 double maximum_yaw_moment=2500.0;
};
struct YawStabilityInput {
 double vehicle_speed=0.0,steer_angle=0.0;
 double measured_yaw_rate=0.0,measured_yaw_acceleration=0.0;
 bool enabled=true;
};
struct YawStabilityOutput {
 double desired_yaw_rate=0.0,yaw_rate_error=0.0;
 double requested_yaw_moment=0.0,requested_left_torque_delta=0.0;
};
// Supervisory yaw-rate controller. It computes a bounded corrective yaw moment
// and its equivalent left-wheel torque shift. It does not itself actuate brakes
// or drivetrain; pass the torque request through the traction-bounded vectoring stage.
inline bool compute_yaw_stability_request(const YawStabilityParameters& p,
                                          const YawStabilityInput& in,
                                          YawStabilityOutput& out) noexcept {
 const double values[]={p.wheelbase,p.track_width,p.wheel_radius,p.maximum_steer_angle,
  p.maximum_yaw_rate,p.yaw_rate_gain,p.yaw_acceleration_gain,p.maximum_yaw_moment,
  in.vehicle_speed,in.steer_angle,in.measured_yaw_rate,in.measured_yaw_acceleration};
 for(double v:values)if(!std::isfinite(v))return false;
 if(p.wheelbase<=0.0||p.track_width<=0.0||p.wheel_radius<=0.0||
    p.maximum_steer_angle<=0.0||p.maximum_steer_angle>=1.5707963267948966||
    p.maximum_yaw_rate<=0.0||p.yaw_rate_gain<0.0||p.yaw_acceleration_gain<0.0||
    p.maximum_yaw_moment<0.0)return false;
 YawStabilityOutput next;
 if(!in.enabled){out=next;return true;}
 const double steer=std::clamp(in.steer_angle,-p.maximum_steer_angle,p.maximum_steer_angle);
 const double desired=std::clamp(in.vehicle_speed*std::tan(steer)/p.wheelbase,
                                 -p.maximum_yaw_rate,p.maximum_yaw_rate);
 const double error=desired-in.measured_yaw_rate;
 const double raw=p.yaw_rate_gain*error-p.yaw_acceleration_gain*in.measured_yaw_acceleration;
 if(!std::isfinite(desired)||!std::isfinite(error)||!std::isfinite(raw))return false;
 const double moment=std::clamp(raw,-p.maximum_yaw_moment,p.maximum_yaw_moment);
 const double delta=-moment*p.wheel_radius/p.track_width;
 if(!std::isfinite(delta))return false;
 next.desired_yaw_rate=desired;
 next.yaw_rate_error=error;
 next.requested_yaw_moment=moment;
 next.requested_left_torque_delta=delta;
 out=next;
 return true;
}
struct YawStabilityActuationInput {
 YawStabilityParameters controller{};
 YawStabilityInput state{};
 double left_torque=0.0,right_torque=0.0;
 double maximum_left_delta=0.0;
 double left_normal_load=0.0,right_normal_load=0.0;
 double friction_coefficient=0.0;
};
struct YawStabilityActuationOutput {
 YawStabilityOutput controller{};
 AxleTorqueVectoringOutput vectoring{};
 double achieved_yaw_moment=0.0,unmet_yaw_moment=0.0;
};
// Composes yaw control with the traction-bounded axle vectoring stage.
// The reported achieved moment is derived from the torque shift actually allowed
// by each wheel's friction capacity, not the unconstrained controller request.
inline bool compute_traction_limited_yaw_actuation(const YawStabilityActuationInput& in,
                                                   YawStabilityActuationOutput& out) noexcept {
 YawStabilityOutput request;
 if(!compute_yaw_stability_request(in.controller,in.state,request))return false;
 AxleTorqueVectoringInput vector_input;
 vector_input.left_torque=in.left_torque;
 vector_input.right_torque=in.right_torque;
 vector_input.requested_left_delta=request.requested_left_torque_delta;
 vector_input.maximum_left_delta=in.maximum_left_delta;
 vector_input.left_normal_load=in.left_normal_load;
 vector_input.right_normal_load=in.right_normal_load;
 vector_input.friction_coefficient=in.friction_coefficient;
 vector_input.wheel_radius=in.controller.wheel_radius;
 vector_input.track_width=in.controller.track_width;
 AxleTorqueVectoringOutput vector_output;
 if(!apply_axle_torque_vectoring(vector_input,vector_output))return false;
 YawStabilityActuationOutput next;
 next.controller=request;
 next.vectoring=vector_output;
 next.achieved_yaw_moment=vector_output.yaw_moment;
 next.unmet_yaw_moment=request.requested_yaw_moment-next.achieved_yaw_moment;
 if(!std::isfinite(next.unmet_yaw_moment))return false;
 out=next;
 return true;
}
struct CenterDifferentialInput {
 double front_left_omega=0.0,front_right_omega=0.0;
 double rear_left_omega=0.0,rear_right_omega=0.0;
 double locking_coefficient=0.0,maximum_transfer_torque=0.0;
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
                        in.maximum_transfer_torque};
 for(double v:values)if(!std::isfinite(v))return false;
 if(in.locking_coefficient<0.0||in.maximum_transfer_torque<0.0)return false;
 const double front_mean=(in.front_left_omega+in.front_right_omega)*0.5;
 const double rear_mean=(in.rear_left_omega+in.rear_right_omega)*0.5;
 const double raw=in.locking_coefficient*(rear_mean-front_mean);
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
