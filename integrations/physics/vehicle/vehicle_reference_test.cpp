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
 // Torque vectoring produces requested yaw moment while conserving axle torque.
 {
  TorqueVectoringOutput out{};
  assert(split_axle_torque_for_yaw(400.0,600.0,.32,1.6,500.0,out));
  assert(near(out.left_wheel_torque+out.right_wheel_torque,400.0));
  assert(near(out.achieved_yaw_moment,600.0));
  assert(out.right_wheel_torque>out.left_wheel_torque&&!out.saturated);
  // Negative yaw reverses the differential split without changing axle sum.
  assert(split_axle_torque_for_yaw(400.0,-600.0,.32,1.6,500.0,out));
  assert(out.left_wheel_torque>out.right_wheel_torque);
  assert(near(out.left_wheel_torque+out.right_wheel_torque,400.0));
  // Saturation preserves total axle torque and reports the achieved yaw.
  assert(split_axle_torque_for_yaw(800.0,2000.0,.32,1.6,500.0,out));
  assert(out.saturated&&near(out.left_wheel_torque,300.0)&&near(out.right_wheel_torque,500.0));
  assert(near(out.left_wheel_torque+out.right_wheel_torque,800.0));
  assert(std::abs(out.achieved_yaw_moment)<2000.0);
  // Base torque beyond the per-wheel limit is rejected transactionally.
  const auto before=out;
  assert(!split_axle_torque_for_yaw(1200.0,0.0,.32,1.6,500.0,out));
  assert(out.left_wheel_torque==before.left_wheel_torque&&out.right_wheel_torque==before.right_wheel_torque);
  assert(!split_axle_torque_for_yaw(100.0,100.0,0.0,1.6,500.0,out));
  assert(out.left_wheel_torque==before.left_wheel_torque&&out.right_wheel_torque==before.right_wheel_torque);
 }
 // Per-wheel ABS/traction supervisory modulation with hysteresis and bounded outputs.
 {
  WheelAssistParameters p;p.abs_slip_threshold=.18;p.traction_slip_threshold=.16;
  p.hysteresis=.025;p.modulation_band=.35;p.minimum_scale=.15;
  WheelAssistState state{};
  assert(step_wheel_assist(p,{-.20,500.0,0.0},state));
  assert(state.abs_active&&state.abs_scale<1.0&&state.abs_scale>=p.minimum_scale);
  // Hysteresis holds ABS active just above the entry threshold.
  assert(step_wheel_assist(p,{-.165,500.0,0.0},state));
  assert(state.abs_active);
  // Recovery beyond the hysteresis band clears ABS and restores brake request.
  assert(step_wheel_assist(p,{-.14,500.0,0.0},state));
  assert(!state.abs_active&&state.abs_scale==1.0);
  // Driven wheel spin invokes traction reduction.
  assert(step_wheel_assist(p,{.22,0.0,400.0},state));
  assert(state.traction_active&&state.traction_scale<1.0&&state.traction_scale>=p.minimum_scale);
  assert(step_wheel_assist(p,{.12,0.0,400.0},state));
  assert(!state.traction_active&&state.traction_scale==1.0);
  // Controls are independent: ABS can be active while TCS is inactive and vice versa.
  assert(step_wheel_assist(p,{-.3,500.0,0.0},state));
  assert(state.abs_active&&!state.traction_active);
  assert(step_wheel_assist(p,{.3,0.0,500.0},state));
  assert(!state.abs_active&&state.traction_active);
  // No requested torque means no unnecessary modulation.
  assert(step_wheel_assist(p,{.5,0.0,0.0},state));
  assert(!state.abs_active&&!state.traction_active&&state.abs_scale==1.0&&state.traction_scale==1.0);
  // Invalid slip/thresholds fail transactionally.
  const auto before=state;
  assert(!step_wheel_assist(p,{std::numeric_limits<double>::quiet_NaN(),100,100},state));
  assert(state.abs_active==before.abs_active&&state.traction_active==before.traction_active&&
         state.abs_scale==before.abs_scale&&state.traction_scale==before.traction_scale);
  auto invalid=p;invalid.modulation_band=0;
  assert(!step_wheel_assist(invalid,{-.3,100,0},state));
  assert(state.abs_active==before.abs_active&&state.traction_active==before.traction_active);
 }
 // Calibrated engine torque curve, gear multiplication and rev limiter.
 {
  const std::array<EngineTorquePoint,3> curve{{{1000,200},{3000,300},{6000,250}}};
  EngineMapParameters p;p.idle_rpm=800;p.redline_rpm=6500;p.rev_limit_rpm=6800;
  p.gear_ratio=2.5;p.final_drive_ratio=1.4;p.driveline_efficiency=.9;
  EngineOutput out{};
  const double wheel_omega=150.0;
  assert(evaluate_engine_map(curve,p,wheel_omega,.5,out));
  const double expected_rpm=wheel_omega*3.5*60.0/(2.0*3.14159265358979323846);
  const double expected_engine_torque=300.0+(expected_rpm-3000.0)*(-50.0)/3000.0;
  assert(near(out.engine_rpm,expected_rpm));
  assert(near(out.engine_torque_nm,expected_engine_torque*.5));
  assert(near(out.axle_torque_nm,expected_engine_torque*.5*3.5*.9));
  assert(!out.rev_limiter_active);
  // Rev limiter cuts torque rather than allowing the engine map to exceed limit.
  assert(evaluate_engine_map(curve,p,3000.0,1.0,out));
  assert(out.rev_limiter_active&&out.engine_torque_nm==0&&out.axle_torque_nm==0);
  // Below idle, engine delivers no positive combustion torque.
  assert(evaluate_engine_map(curve,p,1.0,1.0,out));
  assert(out.engine_torque_nm==0&&out.axle_torque_nm==0);
  // Malformed torque curve or throttle is rejected transactionally.
  const auto before=out;
  const std::array<EngineTorquePoint,3> bad_curve{{{1000,200},{1000,300},{6000,250}}};
  assert(!evaluate_engine_map(bad_curve,p,200.0,.5,out));
  assert(out.engine_rpm==before.engine_rpm&&out.axle_torque_nm==before.axle_torque_nm);
  assert(!evaluate_engine_map(curve,p,200.0,1.5,out));
  assert(out.engine_rpm==before.engine_rpm&&out.axle_torque_nm==before.axle_torque_nm);
 }
 // FWD/RWD/AWD torque routing conserves input axle torque and validates ratios.
 {
  WheelDriveTorques drive{};
  DrivetrainInput input;input.input_torque=800;input.front_axle_fraction=.35;
  input.front_left_fraction=.4;input.rear_left_fraction=.6;
  assert(distribute_drive_torque(DriveLayout::FrontWheelDrive,input,drive));
  assert(near(drive.front_axle,800)&&drive.rear_axle==0);
  assert(near(drive.front_left,320)&&near(drive.front_right,480));
  assert(distribute_drive_torque(DriveLayout::RearWheelDrive,input,drive));
  assert(drive.front_axle==0&&near(drive.rear_axle,800));
  assert(near(drive.rear_left,480)&&near(drive.rear_right,320));
  assert(distribute_drive_torque(DriveLayout::AllWheelDrive,input,drive));
  assert(near(drive.front_axle,280)&&near(drive.rear_axle,520));
  assert(near(drive.front_left+drive.front_right+drive.rear_left+drive.rear_right,800));
  // Negative torque represents engine braking and is conserved too.
  input.input_torque=-250;
  assert(distribute_drive_torque(DriveLayout::AllWheelDrive,input,drive));
  assert(near(drive.front_axle+drive.rear_axle,-250));
  // Invalid ratios and non-finite torque fail without overwriting output.
  const auto before=drive;
  input.front_axle_fraction=1.01;
  assert(!distribute_drive_torque(DriveLayout::AllWheelDrive,input,drive));
  assert(drive.front_axle==before.front_axle&&drive.rear_axle==before.rear_axle);
  input.front_axle_fraction=.5;input.input_torque=std::numeric_limits<double>::infinity();
  assert(!distribute_drive_torque(DriveLayout::FrontWheelDrive,input,drive));
  assert(drive.front_axle==before.front_axle&&drive.rear_axle==before.rear_axle);
 }
 // Four-wheel traction allocator respects each tire's capacity and reports unmet torque.
 {
  FourWheelTractionInput in;
  in.requested_torque=1000;in.wheel_radius=.5;
  in.normal_load={{1000,1000,500,500}};
  in.friction_coefficient={{1.0,.5,1.0,.5}};
  in.preferred_share={{.25,.25,.25,.25}};
  FourWheelTractionOutput out{};
  assert(allocate_traction_limited_torque(in,out));
  const double caps[]={500,250,250,125};
  for(std::size_t i=0;i<4;++i)assert(out.wheel_torque[i]<=caps[i]+1e-10);
  assert(near(out.delivered_torque,1000));
  assert(near(out.unmet_torque,0));
  // Capacity-limited demand is capped and explicitly reported.
  in.requested_torque=2000;
  assert(allocate_traction_limited_torque(in,out));
  assert(near(out.delivered_torque,1125));
  assert(near(out.unmet_torque,875));
  // Negative engine braking torque keeps its sign.
  in.requested_torque=-600;
  assert(allocate_traction_limited_torque(in,out));
  assert(out.delivered_torque<0&&near(out.delivered_torque,-600));
  for(double x:out.wheel_torque)assert(x<=0);
  // A zero-capacity wheel receives no torque; other wheels take available demand.
  in.normal_load[0]=0;in.requested_torque=100;
  assert(allocate_traction_limited_torque(in,out));
  assert(out.wheel_torque[0]==0&&near(out.delivered_torque,100));
  // Zero-preference wheels are deliberately excluded from allocatable capacity.
  in.normal_load={{1000,1000,1000,1000}};
  in.friction_coefficient={{1,1,1,1}};
  in.preferred_share={{1,0,0,0}};
  in.requested_torque=600;
  assert(allocate_traction_limited_torque(in,out));
  assert(near(out.wheel_torque[0],500));
  assert(out.wheel_torque[1]==0&&out.wheel_torque[2]==0&&out.wheel_torque[3]==0);
  assert(near(out.unmet_torque,100));
  // Invalid shares and all-zero shares fail without changing output.
  const auto before=out;
  in.preferred_share={{0,0,0,0}};
  assert(!allocate_traction_limited_torque(in,out));
  assert(out.delivered_torque==before.delivered_torque&&out.unmet_torque==before.unmet_torque);
  in.preferred_share={{.25,.25,.25,.25}};in.normal_load[1]=-1;
  assert(!allocate_traction_limited_torque(in,out));
  assert(out.delivered_torque==before.delivered_torque);
 }
 // Seeded traction allocator capacity/conservation stress across 10,000 four-wheel cases.
 {
  std::uint64_t state=0x4d544254524143ull;
  auto sample=[&](){state^=state<<13;state^=state>>7;state^=state<<17;return static_cast<double>(state>>11)/9007199254740992.0;};
  for(int n=0;n<10000;++n){
   FourWheelTractionInput in;
   in.requested_torque=(sample()*2.0-1.0)*2500.0;
   in.wheel_radius=.2+sample()*.5;
   double total_capacity=0.0;
   for(std::size_t i=0;i<4;++i){
    in.normal_load[i]=sample()*6000.0;
    in.friction_coefficient[i]=.2+sample()*1.4;
    in.preferred_share[i]=.05+sample();
    total_capacity+=in.normal_load[i]*in.friction_coefficient[i]*in.wheel_radius;
   }
   FourWheelTractionOutput out{};
   assert(allocate_traction_limited_torque(in,out));
   assert(near(out.delivered_torque+out.unmet_torque,in.requested_torque,2e-11));
   assert(near(std::abs(out.delivered_torque),std::min(std::abs(in.requested_torque),total_capacity),2e-10));
   for(std::size_t i=0;i<4;++i){
    const double cap=in.normal_load[i]*in.friction_coefficient[i]*in.wheel_radius;
    assert(std::abs(out.wheel_torque[i])<=cap+1e-8);
   }
  }
 }
 // Axle torque vectoring: preserve total torque while respecting each wheel's grip.
 {
  AxleTorqueVectoringInput in;
  in.left_torque=100;in.right_torque=100;
  in.requested_left_delta=40;in.maximum_left_delta=50;
  in.left_normal_load=1000;in.right_normal_load=1000;
  in.friction_coefficient=1.0;in.wheel_radius=.5;in.track_width=1.6;
  AxleTorqueVectoringOutput out{};
  assert(apply_axle_torque_vectoring(in,out));
  assert(near(out.left_torque+out.right_torque,200));
  assert(near(out.left_torque,140)&&near(out.right_torque,60));
  assert(out.yaw_moment<0);
  assert(near(out.yaw_moment,(1.6/(2*.5))*(out.right_torque-out.left_torque)));
  // Saturate the left wheel's available traction and report unmet vectoring.
  in.left_normal_load=220;in.right_normal_load=1000;
  assert(apply_axle_torque_vectoring(in,out));
  assert(near(out.left_torque,110));
  assert(near(out.left_torque+out.right_torque,200));
  assert(near(out.unmet_left_delta,30));
  assert(std::abs(out.left_torque)<=in.friction_coefficient*in.left_normal_load*in.wheel_radius+1e-10);
  assert(std::abs(out.right_torque)<=in.friction_coefficient*in.right_normal_load*in.wheel_radius+1e-10);
  // Reversing the requested delta reverses yaw sign while preserving sum.
  in.left_normal_load=1000;in.requested_left_delta=-40;
  assert(apply_axle_torque_vectoring(in,out));
  assert(out.yaw_moment>0&&near(out.left_torque+out.right_torque,200));
  // Invalid geometry is rejected without changing the output.
  const auto before=out;
  in.track_width=0;
  assert(!apply_axle_torque_vectoring(in,out));
  assert(out.left_torque==before.left_torque&&out.yaw_moment==before.yaw_moment);
 }
 // An axle already outside both wheel capacities has no feasible conservative vectoring solution.
 {
  AxleTorqueVectoringInput in;
  in.left_torque=100;in.right_torque=100;
  in.requested_left_delta=0;in.maximum_left_delta=1000;
  in.left_normal_load=10;in.right_normal_load=10;
  in.friction_coefficient=.5;in.wheel_radius=.2;in.track_width=1.5;
  AxleTorqueVectoringOutput out{7,8,9,10,11};
  assert(!apply_axle_torque_vectoring(in,out));
  assert(out.left_torque==7&&out.right_torque==8&&out.yaw_moment==10);
 }
 // Yaw-rate stability controller produces bounded, directionally consistent vectoring requests.
 {
  YawStabilityParameters p;
  YawStabilityOutput out{};
  assert(compute_yaw_stability_request(p,{10.0,.2,0.0,0.0,true},out));
  assert(out.desired_yaw_rate>0&&out.yaw_rate_error>0);
  assert(out.requested_yaw_moment>0&&out.requested_left_torque_delta<0);
  assert(compute_yaw_stability_request(p,{100.0,.6,-10.0,0.0,true},out));
  assert(near(out.requested_yaw_moment,p.maximum_yaw_moment));
  assert(near(std::abs(out.requested_left_torque_delta),
              p.maximum_yaw_moment*p.wheel_radius/p.track_width));
  assert(compute_yaw_stability_request(p,{-10.0,.2,0.0,0.0,true},out));
  assert(out.desired_yaw_rate<0);
  assert(compute_yaw_stability_request(p,{10.0,.2,1.0,2.0,false},out));
  assert(out.requested_yaw_moment==0&&out.requested_left_torque_delta==0);
  const auto before=out;
  p.wheelbase=0;
  assert(!compute_yaw_stability_request(p,{10.0,.2,0.0,0.0,true},out));
  assert(out.requested_yaw_moment==before.requested_yaw_moment&&
         out.requested_left_torque_delta==before.requested_left_torque_delta);
 }
 // End-to-end yaw request is constrained by individual tire grip before actuation.
 {
  YawStabilityActuationInput in;
  in.state={10.0,.6,-10.0,0.0,true};
  in.left_torque=100;in.right_torque=100;
  in.maximum_left_delta=100;
  in.left_normal_load=100;in.right_normal_load=1000;
  in.friction_coefficient=1.0;
  YawStabilityActuationOutput out{};
  assert(compute_traction_limited_yaw_actuation(in,out));
  assert(out.controller.requested_yaw_moment>0);
  assert(out.vectoring.applied_left_delta<0);
  assert(near(out.vectoring.left_torque+out.vectoring.right_torque,200));
  assert(std::abs(out.vectoring.left_torque)<=33.0+1e-10);
  assert(std::abs(out.vectoring.right_torque)<=330.0+1e-10);
  assert(out.achieved_yaw_moment>0);
  assert(out.achieved_yaw_moment<out.controller.requested_yaw_moment);
  assert(out.unmet_yaw_moment>0);
  // Invalid grip input must not partially overwrite the actuation result.
  const auto before=out;
  in.left_normal_load=-1;
  assert(!compute_traction_limited_yaw_actuation(in,out));
  assert(out.achieved_yaw_moment==before.achieved_yaw_moment&&
         out.unmet_yaw_moment==before.unmet_yaw_moment);
 }
 // Center differential transfers torque toward the slower axle, preserving total torque.
 {
  CenterDifferentialOutput out{99,99,99};
  CenterDifferentialInput in;
  in.front_left_omega=20;in.front_right_omega=20;
  in.rear_left_omega=10;in.rear_right_omega=10;
  in.locking_coefficient=4;in.maximum_transfer_torque=100;
  assert(apply_center_differential(in,out));
  assert(out.front_axle_delta<0&&out.rear_axle_delta>0);
  assert(near(out.front_axle_delta+out.rear_axle_delta,0.0));
  assert(near(out.transferred_torque,-out.front_axle_delta));
  // Clamp the coupling torque to its configured maximum.
  in.maximum_transfer_torque=5;
  assert(apply_center_differential(in,out));
  assert(near(std::abs(out.transferred_torque),5.0));
  // Equal axle speeds and zero lock produce no correction.
  in.front_left_omega=10;in.front_right_omega=10;
  in.rear_left_omega=10;in.rear_right_omega=10;
  assert(apply_center_differential(in,out));
  assert(out.front_axle_delta==0&&out.rear_axle_delta==0);
  in.locking_coefficient=0;in.rear_left_omega=2;in.rear_right_omega=2;
  assert(apply_center_differential(in,out));
  assert(out.transferred_torque==0);
  // Invalid values are rejected transactionally.
  const auto before=out;
  in.locking_coefficient=-1;
  assert(!apply_center_differential(in,out));
  assert(out.front_axle_delta==before.front_axle_delta&&out.rear_axle_delta==before.rear_axle_delta);
 }
 // Slip-based ABS and traction control, including reverse-direction operation.
 {
  WheelControlParameters cp;
  WheelControlOutput co{99.0,0.0,0.0};
  // Free rolling: no intervention.
  assert(evaluate_wheel_controls(cp,{10.0,10.0/.33,false,false},co));
  assert(near(co.longitudinal_slip,0.0)&&co.brake_scale==1.0&&co.drive_scale==1.0);
  // Excessive negative slip under braking reduces brake torque.
  assert(evaluate_wheel_controls(cp,{10.0,7.0/.33,true,false},co));
  assert(co.brake_scale<1.0&&co.drive_scale==1.0);
  // Excessive positive slip under drive reduces drive torque.
  assert(evaluate_wheel_controls(cp,{10.0,13.0/.33,false,true},co));
  assert(co.drive_scale<1.0&&co.brake_scale==1.0);
  // Full intervention is bounded and never produces negative torque scales.
  assert(evaluate_wheel_controls(cp,{10.0,0.0,true,false},co));
  assert(co.brake_scale==0.0&&co.brake_scale>=0.0);
  assert(evaluate_wheel_controls(cp,{10.0,30.0/.33,false,true},co));
  assert(co.drive_scale==0.0&&co.drive_scale>=0.0);
  // Reverse travel uses the same physical slip convention.
  assert(evaluate_wheel_controls(cp,{-10.0,-7.0/.33,true,false},co));
  assert(co.brake_scale<1.0);
  assert(evaluate_wheel_controls(cp,{-10.0,-13.0/.33,false,true},co));
  assert(co.drive_scale<1.0);
  // Invalid wheel radius fails transactionally.
  const auto before=co;
  cp.wheel_radius=0.0;
  assert(!evaluate_wheel_controls(cp,{10.0,10.0,true,true},co));
  assert(co.longitudinal_slip==before.longitudinal_slip&&co.brake_scale==before.brake_scale&&
         co.drive_scale==before.drive_scale);
 }
 // Terrain-aligned combined tire force remains tangent and inside friction circle.
 {
  TerrainTireForceInput in;
  in.normal_x=0;in.normal_y=1;in.normal_z=0;
  in.forward_x=0;in.forward_y=0;in.forward_z=1;
  in.requested_longitudinal=3000;in.requested_lateral=4000;
  in.normal_load=1000;in.friction_coefficient=1.0;
  TerrainTireForceOutput out{};
  assert(resolve_terrain_tire_force(in,out));
  assert(near(std::hypot(out.longitudinal,out.lateral),1000));
  assert(near(out.force_y,0));
  assert(out.force_x>0&&out.force_z>0&&out.friction_scale<1);
  assert(near(std::hypot(out.force_x,out.force_z),1000));
  // Sloped terrain: force is orthogonal to the surface normal.
  in.normal_x=0;in.normal_y=.8;in.normal_z=.6;
  in.forward_x=0;in.forward_y=0;in.forward_z=1;
  in.requested_longitudinal=300;in.requested_lateral=400;
  in.normal_load=1000;in.friction_coefficient=.8;
  assert(resolve_terrain_tire_force(in,out));
  assert(near(out.force_x*in.normal_x+out.force_y*in.normal_y+out.force_z*in.normal_z,0));
  assert(near(std::hypot(out.longitudinal,out.lateral),500));
  // A zero-grip surface yields zero tangential force.
  in.friction_coefficient=0;
  assert(resolve_terrain_tire_force(in,out));
  assert(out.longitudinal==0&&out.lateral==0&&out.friction_scale==0);
  // Invalid/parallel basis or negative load fails transactionally.
  const auto before=out;
  in.normal_load=-1;
  assert(!resolve_terrain_tire_force(in,out));
  assert(out.force_x==before.force_x&&out.force_y==before.force_y&&out.force_z==before.force_z);
  in.normal_load=1000;in.forward_x=0;in.forward_y=.8;in.forward_z=.6;
  assert(!resolve_terrain_tire_force(in,out));
 }
 // 3D contact wrench uses tau = r cross F with a right-handed sign convention.
 {
  ContactWrenchInput in;
  in.force_x=0;in.force_y=0;in.force_z=1000;
  in.contact_x=1;in.contact_y=0;in.contact_z=0;
  in.center_x=0;in.center_y=0;in.center_z=0;
  ContactWrenchOutput out{};
  assert(compute_contact_wrench(in,out));
  assert(near(out.force_z,1000));
  assert(near(out.torque_x,0)&&near(out.torque_y,-1000)&&near(out.torque_z,0));
  // Shift contact point to centre: no torque.
  in.contact_x=0;
  assert(compute_contact_wrench(in,out));
  assert(near(out.torque_x,0)&&near(out.torque_y,0)&&near(out.torque_z,0));
  // General non-axis-aligned cross product.
  in.force_x=2;in.force_y=3;in.force_z=4;
  in.contact_x=5;in.contact_y=6;in.contact_z=7;
  assert(compute_contact_wrench(in,out));
  assert(near(out.torque_x,6*4-7*3));
  assert(near(out.torque_y,7*2-5*4));
  assert(near(out.torque_z,5*3-6*2));
  // Non-finite input fails without modifying output.
  const auto before=out;
  in.force_y=std::numeric_limits<double>::infinity();
  assert(!compute_contact_wrench(in,out));
  assert(out.torque_x==before.torque_x&&out.torque_y==before.torque_y&&out.torque_z==before.torque_z);
 }
 // Bilinear terrain sampling and analytic surface normals on a sloped heightfield.
 {
  const std::array<double,9> heights{{0,2,4,3,5,7,6,8,10}}; // h(x,z)=2x+3z
  HeightfieldView field{heights.data(),3,3,0,0,1,1};
  TerrainSample sample{99,9,9,9};
  assert(sample_heightfield(field,.5,.5,sample));
  assert(near(sample.height,2.5));
  const double norm=std::sqrt(14.0);
  assert(near(sample.normal_x,-2.0/norm));
  assert(near(sample.normal_y,1.0/norm));
  assert(near(sample.normal_z,-3.0/norm));
  // Exact last grid edge is valid and uses the final cell with unit local coordinate.
  assert(sample_heightfield(field,2.0,2.0,sample));
  assert(near(sample.height,10.0));
  // Outside the finite terrain is rejected and output remains unchanged.
  const auto before=sample;
  assert(!sample_heightfield(field,2.0001,1.0,sample));
  assert(sample.height==before.height&&sample.normal_x==before.normal_x);
  // Bad spacing, null storage and non-finite height samples fail closed.
  auto invalid=field;invalid.spacing_x=0;
  assert(!sample_heightfield(invalid,1,1,sample));
  invalid=field;invalid.heights=nullptr;
  assert(!sample_heightfield(invalid,1,1,sample));
  auto bad_heights=heights;bad_heights[4]=std::numeric_limits<double>::quiet_NaN();
  invalid=field;invalid.heights=bad_heights.data();
  assert(!sample_heightfield(invalid,1,1,sample));
  assert(sample.height==before.height&&sample.normal_x==before.normal_x);
 }
 // Wheel contact couples terrain height/normal to suspension penetration and load.
 {
  const std::array<double,9> heights{{0,2,4,3,5,7,6,8,10}};
  HeightfieldView field{heights.data(),3,3,0,0,1,1};
  WheelTerrainContactInput in;
  in.center_x=.5;in.center_z=.5;in.center_y=2.0;in.wheel_radius=.5;
  in.vertical_compression_rate=.2;in.suspension_stiffness=1000;in.suspension_damping=100;
  WheelTerrainContactOutput out{};
  assert(evaluate_wheel_heightfield_contact(field,in,out));
  assert(out.contact&&near(out.penetration,1.0)&&near(out.normal_load,1020));
  assert(out.normal_x<0&&out.normal_y>0&&out.normal_z<0);
  // Airborne wheel: no contact, no normal load.
  in.center_y=3.1;
  assert(evaluate_wheel_heightfield_contact(field,in,out));
  assert(!out.contact&&out.normal_load==0&&out.penetration==0);
  // Damping cannot create a negative normal load.
  in.center_y=2.0;in.vertical_compression_rate=-100;
  assert(evaluate_wheel_heightfield_contact(field,in,out));
  assert(out.contact&&out.normal_load==0);
  // Invalid radius fails without modifying output.
  const auto before=out;
  in.wheel_radius=0;
  assert(!evaluate_wheel_heightfield_contact(field,in,out));
  assert(out.contact==before.contact&&out.normal_load==before.normal_load);
 }
 // Contact wrench uses tau = r cross F with right-handed signs.
 {
  ContactWrenchInput in;
  in.force_z=1000;in.contact_x=1;
  ContactWrenchOutput out{};
  assert(compute_contact_wrench(in,out));
  assert(near(out.torque_y,-1000));
  in={};in.force_x=2;in.force_y=3;in.force_z=4;
  in.contact_x=5;in.contact_y=6;in.contact_z=7;
  assert(compute_contact_wrench(in,out));
  assert(near(out.torque_x,3)&&near(out.torque_y,-6)&&near(out.torque_z,3));
  const auto before=out;
  in.force_y=std::numeric_limits<double>::infinity();
  assert(!compute_contact_wrench(in,out));
  assert(out.torque_y==before.torque_y);
 }
 // Reduced 6-DOF chassis step: force, gravity, torque and normalized quaternion.
 {
  ChassisRigidBodyState s;
  ChassisRigidBodyParameters p;
  p.mass=1000;p.inertia_x=100;p.inertia_y=200;p.inertia_z=300;
  p.gravity_x=0;p.gravity_y=0;p.gravity_z=0;
  ContactWrenchOutput w;w.force_x=1000;w.torque_z=300;
  assert(integrate_chassis_rigid_body(s,p,w,.01));
  assert(near(s.vx,.01)&&near(s.x,.0001));
  assert(near(s.wz,.01));
  const double qn=std::sqrt(s.qx*s.qx+s.qy*s.qy+s.qz*s.qz+s.qw*s.qw);
  assert(near(qn,1.0));
  // Zero force under gravity gives the expected semi-implicit displacement.
  s={};p.gravity_y=-10;w={};
  assert(integrate_chassis_rigid_body(s,p,w,.01));
  assert(near(s.vy,-.1)&&near(s.y,-.001));
  // Body-frame inertia includes the gyroscopic omega cross (I*omega) term.
  s={};p.inertia_x=2;p.inertia_y=3;p.inertia_z=4;w={};
  s.wx=1;s.wy=2;
  assert(integrate_chassis_rigid_body(s,p,w,.01));
  assert(near(s.wz,-.005));
  // A 90-degree body yaw maps world-X torque into negative body-Y torque.
  s={};s.qz=std::sqrt(.5);s.qw=std::sqrt(.5);
  w={};w.torque_x=100;
  assert(integrate_chassis_rigid_body(s,p,w,.01));
  assert(s.wy<0&&s.wx>0); // Off-diagonal inertia couples the body-X response.
  // Full symmetric inertia tensor: off-diagonal terms couple angular axes.
  s={};p.inertia_x=2;p.inertia_y=3;p.inertia_z=4;
  p.inertia_xy=.5;p.inertia_xz=0;p.inertia_yz=0;w={};
  s.wx=1;
  assert(integrate_chassis_rigid_body(s,p,w,.01));
  assert(near(s.wz,-.00125));
  // Applied body-Y torque produces X/Y angular acceleration through I^-1.
  s={};w={};w.torque_y=1;
  assert(integrate_chassis_rigid_body(s,p,w,.01));
  assert(near(s.wx,-.0008695652173913043));
  assert(near(s.wy,.0034782608695652174));
  // Non-positive-definite inertia is rejected atomically.
  const auto tensor_before=s;
  p.inertia_xy=3.0;
  assert(!integrate_chassis_rigid_body(s,p,w,.01));
  assert(s.wx==tensor_before.wx&&s.wy==tensor_before.wy&&s.qw==tensor_before.qw);
  p.inertia_xy=0.5;p.inertia_xz=0;p.inertia_yz=0;
  // Invalid timestep and zero inertia must leave the body unchanged.
  const auto unchanged=s;
  assert(!integrate_chassis_rigid_body(s,p,w,.1));
  assert(s.y==unchanged.y&&s.vy==unchanged.vy);
  p.inertia_z=0;
  assert(!integrate_chassis_rigid_body(s,p,w,.01));
  assert(s.y==unchanged.y&&s.vy==unchanged.vy);
  // Degenerate orientation is rejected atomically.
  p.inertia_z=300;s.qw=0;s.qx=0;s.qy=0;s.qz=0;
  assert(!integrate_chassis_rigid_body(s,p,w,.01));
  assert(s.qw==0&&s.qx==0);
 }
 // Quasi-static pitch/roll load transfer, sign conventions and wheel-lift reporting.
 {
  VehicleLoadTransferParameters p;
  p.mass=1500;p.gravity=10;p.wheelbase=3;p.cg_height=.5;
  p.front_track=1.5;p.rear_track=1.5;
  p.static_front_fraction=.5;p.front_roll_fraction=.5;
  WheelNormalLoads loads{};
  assert(estimate_wheel_normal_loads(p,{},loads));
  assert(near(loads.front_left,3750)&&near(loads.front_right,3750));
  assert(near(loads.rear_left,3750)&&near(loads.rear_right,3750));
  assert(!loads.wheel_lift);
  // Acceleration rearward transfer: total front falls, rear rises.
  assert(estimate_wheel_normal_loads(p,{3.0,0.0},loads));
  assert(near(loads.longitudinal_transfer,750));
  assert(near(loads.front_left+loads.front_right,6750));
  assert(near(loads.rear_left+loads.rear_right,8250));
  // Positive lateral acceleration transfers load to the left/outside wheels.
  assert(estimate_wheel_normal_loads(p,{0.0,2.0},loads));
  assert(loads.front_left>loads.front_right&&loads.rear_left>loads.rear_right);
  const auto left_turn=loads;
  assert(estimate_wheel_normal_loads(p,{0.0,-2.0},loads));
  assert(near(loads.front_left,left_turn.front_right));
  assert(near(loads.front_right,left_turn.front_left));
  assert(near(loads.rear_left,left_turn.rear_right));
  assert(near(loads.rear_right,left_turn.rear_left));
  // Extreme acceleration can unload a wheel; it is clamped and explicitly reported.
  assert(estimate_wheel_normal_loads(p,{0.0,30.0},loads));
  assert(loads.wheel_lift);
  assert(loads.front_right==0.0||loads.rear_right==0.0);
  // Invalid input is transactional.
  const auto before=loads;
  p.front_track=0.0;
  assert(!estimate_wheel_normal_loads(p,{},loads));
  assert(loads.front_left==before.front_left&&loads.rear_right==before.rear_right&&
         loads.wheel_lift==before.wheel_lift);
 }
 // Wheel torque integration: drive, tire reaction and brake must have consistent signs.
 {
  WheelRotationOutput out{123.0,456.0};
  assert(step_wheel_rotation({10.0,2.0,20.0,0.0,0.0,0.0,.1},out));
  assert(near(out.omega,11.0)&&near(out.net_axle_torque,20.0));
  // Tire reaction torque opposes drive torque.
  assert(step_wheel_rotation({10.0,2.0,20.0,0.0,10.0,0.0,.1},out));
  assert(near(out.omega,10.5)&&near(out.net_axle_torque,10.0));
  // Brake stops a slow wheel exactly instead of reversing it.
  assert(step_wheel_rotation({1.0,1.0,0.0,100.0,0.0,0.0,.1},out));
  assert(out.omega==0.0);
  // Brake opposes reverse rotation too.
  assert(step_wheel_rotation({-2.0,1.0,0.0,5.0,0.0,0.0,.1},out));
  assert(near(out.omega,-1.5));
  // Invalid inertia / brake input fails without changing output.
  out={7.0,8.0};
  assert(!step_wheel_rotation({1.0,0.0,0.0,1.0,0.0,0.0,.1},out));
  assert(out.omega==7.0&&out.net_axle_torque==8.0);
  assert(!step_wheel_rotation({1.0,1.0,0.0,-1.0,0.0,0.0,.1},out));
  assert(out.omega==7.0&&out.net_axle_torque==8.0);
 }
 // Four-corner vertical suspension: symmetric bump, roll response and transactional rejection.
 {
  FourCornerSuspensionParameters p4;
  p4.front_left={1000,100,0.30};p4.front_right=p4.front_left;
  p4.rear_left=p4.front_left;p4.rear_right=p4.front_left;
  p4.front_anti_roll={500,50,0};p4.rear_anti_roll={500,50,0};
  FourCornerSuspensionOutput out{};
  FourCornerSuspensionInput in{};
  in.front_left_travel=.01;in.front_right_travel=.01;
  in.rear_left_travel=.01;in.rear_right_travel=.01;
  assert(evaluate_four_corner_suspension(p4,in,out));
  assert(near(out.front_left_force,10)&&near(out.front_right_force,10));
  assert(near(out.rear_left_force,10)&&near(out.rear_right_force,10));
  // Pure left-side compression creates equal/opposite anti-roll correction.
  in.front_left_travel=.02;in.front_right_travel=0;
  assert(evaluate_four_corner_suspension(p4,in,out));
  const double front_sum=out.front_left_force+out.front_right_force;
  assert(near(front_sum,20)); // anti-roll internal forces cancel; spring sum remains 20 N
  assert(out.front_left_force<20&&out.front_right_force>0);
  // Swap left/right input: output swaps exactly.
  const auto first=out;
  std::swap(in.front_left_travel,in.front_right_travel);
  assert(evaluate_four_corner_suspension(p4,in,out));
  assert(near(out.front_left_force,first.front_right_force));
  assert(near(out.front_right_force,first.front_left_force));
  // Invalid inputs must not partially overwrite output.
  const auto before=out;
  in.rear_right_rate=std::numeric_limits<double>::quiet_NaN();
  assert(!evaluate_four_corner_suspension(p4,in,out));
  assert(out.front_left_force==before.front_left_force&&out.front_right_force==before.front_right_force&&
         out.rear_left_force==before.rear_left_force&&out.rear_right_force==before.rear_right_force);
 }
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
