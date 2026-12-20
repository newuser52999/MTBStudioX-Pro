// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "mtb_fighting_ragdoll.hpp"
#include <algorithm>
#include <cmath>

namespace mtb::fighting::advanced::ragdoll {
namespace {
constexpr float Pi=3.14159265358979323846f,Dt=1.0f/120.0f/4.0f;
constexpr float PositionCap=10000,SpeedCap=40,AngularCap=30,CorrectionCap=.06f;
Position add(Position a,Position b)noexcept{return {a.x+b.x,a.y+b.y,a.z+b.z};}
Position sub(Position a,Position b)noexcept{return {a.x-b.x,a.y-b.y,a.z-b.z};}
Position mul(Position a,float s)noexcept{return {a.x*s,a.y*s,a.z*s};}
float dot(Position a,Position b)noexcept{return a.x*b.x+a.y*b.y+a.z*b.z;}
Position cross(Position a,Position b)noexcept{
 return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
float length(Position a)noexcept{return std::sqrt(dot(a,a));}
Position unit(Position a,Position fallback={1,0,0})noexcept{
 const float n=length(a);return n>1e-7f?mul(a,1/n):fallback;
}
Position cap(Position a,float maximum)noexcept{
 const float n=length(a);return n>maximum?mul(a,maximum/n):a;
}
bool scalar(float x,float lo,float hi)noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
bool bounded(Position p,float limit)noexcept{return scalar(p.x,-limit,limit)&&scalar(p.y,-limit,limit)&&scalar(p.z,-limit,limit);}
Rotation product(Rotation a,Rotation b)noexcept{
 return {a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z,
 a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
 a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
 a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w};
}
Rotation inverse(Rotation q)noexcept{return {q.w,-q.x,-q.y,-q.z};}
float qdot(Rotation a,Rotation b)noexcept{return a.w*b.w+a.x*b.x+a.y*b.y+a.z*b.z;}
Rotation normalized(Rotation q)noexcept{
 const float n=std::sqrt(qdot(q,q));
 if(n<1e-7f)return {};
 return {q.w/n,q.x/n,q.y/n,q.z/n};
}
Rotation shortest(Rotation q)noexcept{return q.w<0?Rotation{-q.w,-q.x,-q.y,-q.z}:q;}
Rotation axis_angle(Position axis,float angle)noexcept{
 axis=unit(axis);const float half=angle*.5f,s=std::sin(half);
 return {std::cos(half),s*axis.x,s*axis.y,s*axis.z};
}
Position rotation_vector(Rotation q)noexcept{
 q=shortest(normalized(q));const Position v{q.x,q.y,q.z};const float n=length(v);
 return n>1e-7f?mul(v,2*std::atan2(n,q.w)/n):Position{};
}
Rotation from_vector(Position v)noexcept{
 const float n=length(v);return n>1e-7f?axis_angle(v,n):Rotation{};
}
Position rotate(Rotation q,Position v)noexcept{
 const auto p=product(product(q,{0,v.x,v.y,v.z}),inverse(q));return {p.x,p.y,p.z};
}
Rotation interpolate(Rotation a,Rotation b,float t)noexcept{
 if(qdot(a,b)<0)b={-b.w,-b.x,-b.y,-b.z};
 return normalized({a.w+(b.w-a.w)*t,a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t});
}
bool quaternion(Rotation q)noexcept{
 return scalar(q.w,-1.01f,1.01f)&&scalar(q.x,-1.01f,1.01f)&&scalar(q.y,-1.01f,1.01f)&&scalar(q.z,-1.01f,1.01f)&&scalar(qdot(q,q),.98f,1.02f);
}
bool transform(Transform t)noexcept{return bounded(t.position,PositionCap)&&quaternion(t.rotation);}
void rotate_body(Body&b,Position delta)noexcept{
 b.transform.rotation=normalized(product(from_vector(delta),b.transform.rotation));
}
void solve_distance(Body&a,Body&b,const Bone&pa,const Bone&pb,float&lambda)noexcept{
 const auto diff=sub(b.transform.position,a.transform.position);
 const float dist=length(diff);
 const auto dir=unit(diff,rotate(a.transform.rotation,unit(pb.rest_direction)));
 const float alpha=pb.compliance/(Dt*Dt),sum=pa.inverse_mass+pb.inverse_mass;
 if(sum<=0)return;
 const float dl=std::clamp((-(dist-pb.rest_length)-alpha*lambda)/(sum+alpha),
                           -CorrectionCap/std::max(pa.inverse_mass,pb.inverse_mass),
                            CorrectionCap/std::max(pa.inverse_mass,pb.inverse_mass));
 lambda+=dl;
 a.transform.position=sub(a.transform.position,mul(dir,pa.inverse_mass*dl));
 b.transform.position=add(b.transform.position,mul(dir,pb.inverse_mass*dl));
}
// Swing/twist decomposition in the joint's authored rest-local frame.
// A zero swing angle acts as a hinge; twist bounds limit hinge travel.
void solve_rotation(Body&a,Body&b,const Bone&pa,const Bone&pb)noexcept{
 const float wa=pa.inverse_inertia,wb=pb.inverse_inertia,sum=wa+wb;
 if(sum<=0)return;
 const auto parent_rest=normalized(product(a.transform.rotation,pb.rest_local_rotation));
 const auto relative=shortest(normalized(product(inverse(parent_rest),b.transform.rotation)));
 const auto axis=unit(pb.twist_axis);
 const float along=dot({relative.x,relative.y,relative.z},axis);
 const auto twist=shortest(normalized({relative.w,axis.x*along,axis.y*along,axis.z*along}));
 const auto swing=shortest(normalized(product(relative,inverse(twist))));
 const auto swing_delta=cap(rotation_vector(swing),pb.swing_limit);
 const float twist_angle=2*std::atan2(dot({twist.x,twist.y,twist.z},axis),twist.w);
 const auto limited=product(from_vector(swing_delta),axis_angle(axis,std::clamp(twist_angle,pb.twist_min,pb.twist_max)));
 const auto desired=normalized(product(parent_rest,limited));
 const auto correction=cap(rotation_vector(product(desired,inverse(b.transform.rotation))),.4f);
 if(wa>0)rotate_body(a,mul(correction,-wa/sum));
 if(wb>0)rotate_body(b,mul(correction,wb/sum));
}
// Closest points on two finite capsule line segments; handles points, nearly
// parallel directions and clamped endpoints without normalizing zero vectors.
struct Segment {Position a,b;};
Segment segment(const Body&body,const Bone&desc)noexcept{
 const auto axis=mul(rotate(normalized(body.transform.rotation),unit(desc.capsule_axis)),desc.capsule_half_length);
 return {sub(body.transform.position,axis),add(body.transform.position,axis)};
}
float floor_extent(const Body&body,const Bone&desc)noexcept{
 return desc.radius+std::abs(rotate(normalized(body.transform.rotation),unit(desc.capsule_axis)).y)*desc.capsule_half_length;
}
struct Closest {Position a,b;};
Closest closest(Segment a,Segment b)noexcept{
 const auto d1=sub(a.b,a.a),d2=sub(b.b,b.a),r=sub(a.a,b.a);
 const float aa=dot(d1,d1),ee=dot(d2,d2),f=dot(d2,r);
 constexpr float tiny=1e-12f;
 float s=0,t=0;
 if(aa<=tiny&&ee<=tiny)return {a.a,b.a};
 if(aa<=tiny)t=std::clamp(f/ee,0.0f,1.0f);
 else{
  const float c=dot(d1,r);
  if(ee<=tiny)s=std::clamp(-c/aa,0.0f,1.0f);
  else{
   const float bd=dot(d1,d2),denom=aa*ee-bd*bd;
   if(denom>1e-6f*aa*ee)s=std::clamp((bd*f-c*ee)/denom,0.0f,1.0f);
   t=(bd*s+f)/ee;
   if(t<0){t=0;s=std::clamp(-c/aa,0.0f,1.0f);}
   else if(t>1){t=1;s=std::clamp((bd-c)/aa,0.0f,1.0f);}
  }
 }
 return {add(a.a,mul(d1,s)),add(b.a,mul(d2,t))};
}
Position separation_axis(Segment a,Segment b)noexcept{
 const auto d1=sub(a.b,a.a),d2=sub(b.b,b.a);
 const auto n=cross(d1,d2);
 if(length(n)>1e-6f)return unit(n);
 const auto d=length(d1)>=length(d2)?d1:d2;
 if(length(d)<1e-6f)return {1,0,0};
 const auto u=unit(d);
 const Position reference=std::abs(u.x)<.8f?Position{1,0,0}:Position{0,1,0};
 return unit(cross(u,reference));
}
// One unilateral contact projection. Scalar inverse inertia is an isotropic
// presentation approximation; angular corrections are clamped with linear ones.
void separate(Body&a,Body&b,const Bone&pa,const Bone&pb)noexcept{
 // Bounding-sphere rejection before segment work.
 const float radius=pa.radius+pb.radius+pa.capsule_half_length+pb.capsule_half_length;
 const auto centre_delta=sub(b.transform.position,a.transform.position);
 if(dot(centre_delta,centre_delta)>=radius*radius)return;
 const auto sa=segment(a,pa),sb=segment(b,pb);
 const auto points=closest(sa,sb);
 const auto delta=sub(points.b,points.a);
 const float dist=length(delta),penetration=pa.radius+pb.radius-dist;
 if(penetration<=0)return;
 const auto dir=unit(delta,separation_axis(sa,sb));
 const auto ga=cross(sub(points.a,a.transform.position),dir);
 const auto gb=cross(sub(points.b,b.transform.position),dir);
 const float wa=pa.inverse_mass,wb=pb.inverse_mass,ia=pa.inverse_inertia,ib=pb.inverse_inertia;
 const float w=wa+wb+ia*dot(ga,ga)+ib*dot(gb,gb);
 if(w<=1e-9f)return;
 float dl=penetration/w;
 if(const float m=std::max(wa,wb);m>0)dl=std::min(dl,CorrectionCap/m);
 if(const float m=std::max(ia*length(ga),ib*length(gb));m>0)dl=std::min(dl,.2f/m);
 a.transform.position=sub(a.transform.position,mul(dir,dl*wa));
 b.transform.position=add(b.transform.position,mul(dir,dl*wb));
 if(ia>0)rotate_body(a,mul(ga,-ia*dl));
 if(ib>0)rotate_body(b,mul(gb,ib*dl));
}
bool valid_anchor(const Rig&a,const Rig&b,const PairAnchor&anchor)noexcept{
 return anchor.bone_a<a.count&&anchor.bone_b<b.count&&
        bounded(anchor.local_a,1)&&bounded(anchor.local_b,1)&&
        length(anchor.local_a)<=1&&length(anchor.local_b)<=1&&
        scalar(anchor.compliance,0,.01f)&&quaternion(anchor.rest_relative)&&
        bounded(anchor.twist_axis,1.01f)&&scalar(length(anchor.twist_axis),.99f,1.01f)&&
        scalar(anchor.swing_limit,0,Pi)&&scalar(anchor.twist_min,-Pi,Pi)&&scalar(anchor.twist_max,anchor.twist_min,Pi);
}
// Point-to-point XPBD, in three fixed world axis orders. Recompute lever arms
// after each correction; each scalar multiplier persists for this substep.
void solve_anchor(Body&a,Body&b,const Bone&pa,const Bone&pb,const PairAnchor&anchor,
                  std::array<float,3>&lambda)noexcept{
 constexpr std::array<Position,3>axes{{{1,0,0},{0,1,0},{0,0,1}}};
 const float alpha=anchor.compliance/(Dt*Dt);
 for(std::size_t i=0;i<axes.size();++i){
  const auto axis=axes[i];
  const auto ra=rotate(normalized(a.transform.rotation),anchor.local_a);
  const auto rb=rotate(normalized(b.transform.rotation),anchor.local_b);
  const auto error=sub(add(b.transform.position,rb),add(a.transform.position,ra));
  const auto ga=cross(ra,axis),gb=cross(rb,axis);
  const float wa=pa.inverse_mass,wb=pb.inverse_mass,ia=pa.inverse_inertia,ib=pb.inverse_inertia;
  const float w=wa+wb+ia*dot(ga,ga)+ib*dot(gb,gb);
  if(w<=1e-9f)continue;
  float dl=(-dot(error,axis)-alpha*lambda[i])/(w+alpha);
  if(const float m=std::max(wa,wb);m>0)dl=std::clamp(dl,-CorrectionCap/m,CorrectionCap/m);
  if(const float m=std::max(ia*length(ga),ib*length(gb));m>0)dl=std::clamp(dl,-.2f/m,.2f/m);
  lambda[i]+=dl;
  a.transform.position=sub(a.transform.position,mul(axis,wa*dl));
  b.transform.position=add(b.transform.position,mul(axis,wb*dl));
  if(ia>0)rotate_body(a,mul(ga,-ia*dl));
  if(ib>0)rotate_body(b,mul(gb,ib*dl));
 }
 if(anchor.limit_rotation){
  auto joint=pb;
  joint.rest_local_rotation=anchor.rest_relative;joint.twist_axis=anchor.twist_axis;
  joint.swing_limit=anchor.swing_limit;joint.twist_min=anchor.twist_min;joint.twist_max=anchor.twist_max;
  solve_rotation(a,b,pa,joint);
 }
}
bool falling(const Fighter&f)noexcept{return f.state==advanced::State::Knockdown||f.state==advanced::State::Knockout;}
bool scale_valid(float scale)noexcept{return scalar(scale,.000001f,1.0f);}
Position velocity(const Fighter&f,float scale)noexcept{
 const float factor=scale*static_cast<float>(SimulationHz);
 return cap({static_cast<float>(f.velocity.x)*factor,static_cast<float>(f.velocity.y)*factor,static_cast<float>(f.velocity.z)*factor},SpeedCap);
}
}
bool valid(const Rig&r)noexcept{
 if(!r.revision||!r.count||r.count>MaxBones)return false;
 for(std::size_t i=0;i<r.count;++i){
  const auto&b=r.bones[i];
  if((i==0?b.parent!=NoParent:b.parent>=i)||
     !scalar(b.radius,.005f,.5f)||!scalar(b.capsule_half_length,0,1)||
     !bounded(b.capsule_axis,1.01f)||!scalar(length(b.capsule_axis),.99f,1.01f)||!scalar(b.inverse_mass,0,100)||!scalar(b.inverse_inertia,0,100)||
     (b.inverse_mass>0&&b.inverse_mass<.0001f)||(b.inverse_inertia>0&&b.inverse_inertia<.0001f)||
     !scalar(b.rest_length,.01f,2)||!scalar(b.compliance,0,.01f)||
     !bounded(b.rest_direction,1.01f)||!scalar(length(b.rest_direction),.99f,1.01f)||
     !bounded(b.twist_axis,1.01f)||!scalar(length(b.twist_axis),.99f,1.01f)||
     !quaternion(b.rest_local_rotation)||!scalar(b.swing_limit,0,Pi)||
     !scalar(b.twist_min,-Pi,Pi)||!scalar(b.twist_max,b.twist_min,Pi))return false;
 }
 return true;
}
bool valid(const Rig&r,const Pose&p)noexcept{
 if(!valid(r)||p.count!=r.count)return false;
 for(std::size_t i=0;i<r.count;++i)if(!transform(p.bones[i]))return false;
 return true;
}
bool valid(const Rig&r,const State&s)noexcept{
 if(!valid(r)||s.count!=r.count||s.rig_revision!=r.revision||s.quiet_ticks>30||(s.asleep&&s.quiet_ticks!=30))return false;
 for(std::size_t i=0;i<r.count;++i){
  const auto&b=s.bodies[i];
  if(!transform(b.transform)||!bounded(b.velocity,SpeedCap+.01f)||!bounded(b.angular_velocity,AngularCap+.01f)||length(b.velocity)>SpeedCap+.01f||length(b.angular_velocity)>AngularCap+.01f||
     (s.asleep&&(b.velocity!=Position{}||b.angular_velocity!=Position{})))return false;
 }
 return true;
}
bool activate(const Rig&r,const Pose&p,Position v,State&out)noexcept{
 if(!valid(r,p)||!bounded(v,SpeedCap))return false;
 State s{};s.rig_revision=r.revision;s.count=r.count;
 for(std::size_t i=0;i<r.count;++i){
  s.bodies[i].transform=p.bones[i];
  s.bodies[i].transform.rotation=normalized(p.bones[i].rotation);
  if(r.bones[i].inverse_mass>0)s.bodies[i].velocity=cap(v,SpeedCap);
 }
 out=s;return true;
}
bool kick(const Rig&r,State&s,std::uint8_t index,Position linear,Position angular)noexcept{
 if(!valid(r,s)||index>=s.count||!bounded(linear,1000)||!bounded(angular,1000))return false;
 const auto&desc=r.bones[index];if(desc.inverse_mass==0&&desc.inverse_inertia==0)return false;
 auto next=s;auto&b=next.bodies[index];
 b.velocity=cap(add(b.velocity,mul(linear,desc.inverse_mass)),SpeedCap);
 b.angular_velocity=cap(add(b.angular_velocity,mul(angular,desc.inverse_inertia)),AngularCap);
 next.asleep=false;next.quiet_ticks=0;s=next;return true;
}
bool valid(const Rig&a,const Rig&b,const PairConstraints&p)noexcept{
 if(!valid(a)||!valid(b)||p.count>MaxPairAnchors)return false;
 for(std::size_t i=0;i<p.count;++i){
  const auto&anchor=p.anchors[i];
  if(!valid_anchor(a,b,anchor))return false;
  for(std::size_t j=0;j<i;++j){
   const auto&previous=p.anchors[j];
   if(previous.bone_a==anchor.bone_a&&previous.bone_b==anchor.bone_b&&
      previous.local_a==anchor.local_a&&previous.local_b==anchor.local_b)return false;
  }
 }
 return true;
}
namespace {
struct Lane {
 const Rig* rig;
 const Pose* target;
 const Control* control;
 State* state;
};
bool control_valid(const Control&c)noexcept{return scalar(c.drive,0,1)&&scalar(c.floor_y,-100,100);}
void wake(State&s)noexcept{s.asleep=false;s.quiet_ticks=0;}
bool keep_sleep(const Lane&lane)noexcept{
 const auto&r=*lane.rig;const auto&target=*lane.target;
 const auto&control=*lane.control;const auto&s=*lane.state;
 if(!s.asleep||control.drive>0)return false;
 bool contact=false;
 for(std::size_t i=0;i<r.count;++i){
  const auto&desc=r.bones[i];const auto&b=s.bodies[i];
  if(desc.inverse_mass==0&&length(sub(b.transform.position,target.bones[i].position))>.001f)return false;
  if(desc.inverse_inertia==0&&std::abs(qdot(b.transform.rotation,target.bones[i].rotation))<.99999f)return false;
  if(desc.inverse_mass>0){
   const float separation=b.transform.position.y-control.floor_y-floor_extent(b,desc);
   if(separation<-.001f)return false;
   if(std::abs(separation)<=.001f)contact=true;
  }
 }
 return contact;
}
bool suppress(const PairConstraints&p,std::size_t a,std::size_t b)noexcept{
 for(std::size_t i=0;i<p.count;++i){
  const auto&anchor=p.anchors[i];
  if(anchor.suppress_contact&&anchor.bone_a==a&&anchor.bone_b==b)return true;
 }
 return false;
}
// Both rigs, when present, participate in the SAME substeps. This avoids applying
// impulses to an already reconstructed velocity and avoids double integration.
bool simulate(std::span<const Lane>lanes,const PairConstraints&pair)noexcept{
 const bool paired=lanes.size()==2;
 if(!paired&&keep_sleep(lanes[0]))return true;
 for(const auto&lane:lanes)if(paired||lane.state->asleep)wake(*lane.state);
 std::array<bool,2>floor_contact{};
 for(int substep=0;substep<4;++substep){
  std::array<std::array<Transform,MaxBones>,2>previous{};
  std::array<std::array<float,MaxBones>,2>lambda{};
  std::array<std::array<float,3>,MaxPairAnchors>pair_lambda{};
  for(std::size_t j=0;j<lanes.size();++j){
   const auto&lane=lanes[j];const auto&r=*lane.rig;const auto&target=*lane.target;
   const auto&control=*lane.control;auto&next=*lane.state;
   for(std::size_t i=0;i<r.count;++i){
    auto&b=next.bodies[i];const auto&desc=r.bones[i];previous[j][i]=b.transform;
    if(desc.inverse_mass>0){
     const auto accel=add(Position{0,-9.81f,0},mul(sub(target.bones[i].position,b.transform.position),100*control.drive));
     b.velocity=cap(mul(add(b.velocity,mul(accel,Dt)),1-Dt*(2+8*control.drive)),SpeedCap);
     b.transform.position=add(b.transform.position,mul(b.velocity,Dt));
    }else{b.transform.position=target.bones[i].position;b.velocity={};}
    if(desc.inverse_inertia>0){
     const auto error=rotation_vector(product(target.bones[i].rotation,inverse(b.transform.rotation)));
     b.angular_velocity=cap(mul(add(b.angular_velocity,mul(error,80*control.drive*Dt)),1-Dt*(3+8*control.drive)),AngularCap);
     rotate_body(b,mul(b.angular_velocity,Dt));
    }else{b.transform.rotation=normalized(target.bones[i].rotation);b.angular_velocity={};}
   }
  }
  for(int iter=0;iter<8;++iter){
   for(std::size_t j=0;j<lanes.size();++j){
    const auto&lane=lanes[j];const auto&r=*lane.rig;auto&next=*lane.state;
    for(std::size_t i=1;i<r.count;++i){
     const auto parent=r.bones[i].parent;
     solve_distance(next.bodies[parent],next.bodies[i],r.bones[parent],r.bones[i],lambda[j][i]);
     solve_rotation(next.bodies[parent],next.bodies[i],r.bones[parent],r.bones[i]);
    }
    for(std::size_t i=0;i<r.count;++i)for(std::size_t k=i+1;k<r.count;++k){
     if(r.bones[k].parent!=i)separate(next.bodies[i],next.bodies[k],r.bones[i],r.bones[k]);
    }
   }
   if(paired){
    const auto&ra=*lanes[0].rig;const auto&rb=*lanes[1].rig;
    auto&sa=*lanes[0].state;auto&sb=*lanes[1].state;
    for(std::size_t i=0;i<pair.count;++i){
     const auto&anchor=pair.anchors[i];
     solve_anchor(sa.bodies[anchor.bone_a],sb.bodies[anchor.bone_b],
                  ra.bones[anchor.bone_a],rb.bones[anchor.bone_b],anchor,pair_lambda[i]);
    }
    for(std::size_t i=0;i<ra.count;++i)for(std::size_t k=0;k<rb.count;++k){
     if(!suppress(pair,i,k))separate(sa.bodies[i],sb.bodies[k],ra.bones[i],rb.bones[k]);
    }
   }
   for(const auto&lane:lanes){
    const auto&r=*lane.rig;auto&next=*lane.state;
    for(std::size_t i=0;i<r.count;++i){
     auto&b=next.bodies[i];const auto&desc=r.bones[i];
     if(desc.inverse_mass>0)b.transform.position.y=std::max(b.transform.position.y,lane.control->floor_y+floor_extent(b,desc));
    }
   }
  }
  for(std::size_t j=0;j<lanes.size();++j){
   const auto&lane=lanes[j];const auto&r=*lane.rig;auto&next=*lane.state;
   floor_contact[j]=false;
   for(std::size_t i=0;i<r.count;++i){
    auto&b=next.bodies[i];const auto&desc=r.bones[i];
    if(desc.inverse_mass>0){
     b.velocity=cap(mul(sub(b.transform.position,previous[j][i].position),1/Dt),SpeedCap);
     if(b.transform.position.y<=lane.control->floor_y+floor_extent(b,desc)+.0002f){
      floor_contact[j]=true;
      if(b.velocity.y<0)b.velocity.y=0;
      b.velocity.x*=.8f;b.velocity.z*=.8f;
     }
    }
    if(desc.inverse_inertia>0)b.angular_velocity=cap(mul(rotation_vector(product(b.transform.rotation,inverse(previous[j][i].rotation))),1/Dt),AngularCap);
   }
   if(!valid(r,next))return false;
  }
 }
 // Pair solves keep both awake; otherwise an asleep participant could miss
 // a newly arriving collision or force. Resume normal sleep once separated.
 if(!paired){
  const auto&lane=lanes[0];const auto&r=*lane.rig;auto&next=*lane.state;
  bool quiet=floor_contact[0]&&lane.control->drive==0;
  for(std::size_t i=0;i<r.count;++i){
   const auto&b=next.bodies[i];
   quiet=quiet&&length(b.velocity)<.04f&&length(b.angular_velocity)<.08f;
  }
  next.quiet_ticks=quiet?static_cast<std::uint16_t>(std::min(30,int(next.quiet_ticks)+1)):0;
  if(next.quiet_ticks==30){
   next.asleep=true;
   for(std::size_t i=0;i<r.count;++i){next.bodies[i].velocity={};next.bodies[i].angular_velocity={};}
  }
 }
 return true;
}
}
bool step(const Rig&r,const Pose&target,const Control&control,State&s)noexcept{
 if(!valid(r,s)||!valid(r,target)||!control_valid(control))return false;
 auto next=s;const std::array<Lane,1>lanes{{{&r,&target,&control,&next}}};
 if(!simulate(lanes,{}))return false;
 s=next;return true;
}
bool step_pair(const Rig&ra,const Pose&pa,const Control&ca,State&a,
               const Rig&rb,const Pose&pb,const Control&cb,State&b,
               const PairConstraints&pair)noexcept{
 if(&a==&b||!valid(ra,a)||!valid(rb,b)||!valid(ra,pa)||!valid(rb,pb)||
    !control_valid(ca)||!control_valid(cb)||ca.floor_y!=cb.floor_y||!valid(ra,rb,pair))return false;
 auto na=a,nb=b;
 const std::array<Lane,2>lanes{{{&ra,&pa,&ca,&na},{&rb,&pb,&cb,&nb}}};
 if(!simulate(lanes,pair))return false;
 a=na;b=nb;return true;
}
bool apply_pair_impulse(const Rig&ra,State&a,const Rig&rb,State&b,
                        const PairAnchor&anchor,Position impulse)noexcept{
 if(&a==&b||!valid(ra,a)||!valid(rb,b)||!valid_anchor(ra,rb,anchor)||!bounded(impulse,1000))return false;
 auto na=a,nb=b;
 auto&ba=na.bodies[anchor.bone_a];auto&bb=nb.bodies[anchor.bone_b];
 const auto&da=ra.bones[anchor.bone_a];const auto&db=rb.bones[anchor.bone_b];
 const auto world_a=add(ba.transform.position,rotate(normalized(ba.transform.rotation),anchor.local_a));
 const auto world_b=add(bb.transform.position,rotate(normalized(bb.transform.rotation),anchor.local_b));
 // A release impulse is a contact impulse, not a force couple across an
 // arbitrarily separated pair. Use a shared application point to preserve
 // total angular impulse in addition to total free-body linear impulse.
 const auto gap=sub(world_b,world_a);
 if(length(gap)>.02f)return false;
 const auto point=add(world_a,mul(gap,.5f));
 const auto arm_a=sub(point,ba.transform.position);
 const auto arm_b=sub(point,bb.transform.position);
 ba.velocity=sub(ba.velocity,mul(impulse,da.inverse_mass));
 bb.velocity=add(bb.velocity,mul(impulse,db.inverse_mass));
 ba.angular_velocity=sub(ba.angular_velocity,mul(cross(arm_a,impulse),da.inverse_inertia));
 bb.angular_velocity=add(bb.angular_velocity,mul(cross(arm_b,impulse),db.inverse_inertia));
 // Do not independently saturate the impulses; reject both if either cap fails.
 if(length(ba.velocity)>SpeedCap||length(bb.velocity)>SpeedCap||
    length(ba.angular_velocity)>AngularCap||length(bb.angular_velocity)>AngularCap)return false;
 wake(na);wake(nb);
 if(!valid(ra,na)||!valid(rb,nb))return false;
 a=na;b=nb;return true;
}
bool mix_pose(const Rig&r,const Pose&target,const State&s,float blend,Pose&out)noexcept{
 if(!valid(r,target)||!valid(r,s)||!scalar(blend,0,1))return false;
 Pose p=target;
 for(std::size_t i=0;i<r.count;++i){
  const auto&b=s.bodies[i].transform;const auto&a=target.bones[i];
  p.bones[i].position=add(a.position,mul(sub(b.position,a.position),blend));
  p.bones[i].rotation=interpolate(a.rotation,b.rotation,blend);
 }
 out=p;return true;
}
bool bind(const World&w,Id id,const Rig&r,const Pose&pose,float scale,Presentation&out)noexcept{
 Fighter f{};
 if(!w.get(id,f)||!valid(r,pose)||!scale_valid(scale))return false;
 Presentation p{};p.fighter=id;p.frame=w.frame();p.hitstop=f.hitstop;p.bound=true;
 if(!activate(r,pose,falling(f)?velocity(f,scale):Position{},p.physics))return false;
 p.active=falling(f);p.blend=p.active?1.0f:0.0f;out=p;return true;
}
bool advance(const World&w,const Rig&r,const Pose&pose,float scale,Presentation&out)noexcept{
 Fighter f{};
 if(!out.bound||!w.get(out.fighter,f)||out.frame==UINT64_MAX||w.frame()!=out.frame+1||
    !valid(r,pose)||!valid(r,out.physics)||!scale_valid(scale)||!scalar(out.blend,0,1))return false;
 auto p=out;
 const bool formerly_held=p.held_pair;
 if(formerly_held){
  GrappleState g{};
  // Joint solve owns both presentation frames while held; reject a separate
  // advance instead of inadvertently integrating one participant twice.
  if(w.grapple(p.fighter,g))return false;
  p.held_pair=false;p.held_partner={};
 }
 if(falling(f)&&(!p.active||formerly_held)){
  // Preserve the final held pose on release; replace BOTH linear and angular
  // velocities with the authoritative World handoff (no double impulse).
  Pose handoff=pose;
  if(formerly_held)for(std::size_t i=0;i<r.count;++i)handoff.bones[i]=p.physics.bodies[i].transform;
  if(!activate(r,handoff,velocity(f,scale),p.physics))return false;
  p.active=true;p.blend=1;
 }else if(p.active&&!p.hitstop){
  const bool knocked=falling(f);
  if(!step(r,pose,{knocked?.10f:.65f,0},p.physics))return false;
  p.blend=knocked?1.0f:std::max(0.0f,p.blend-1.0f/24.0f);
  if(p.blend<=.00001f){p.blend=0;p.active=false;}
 }
 p.frame=w.frame();p.hitstop=f.hitstop;out=p;return true;
}
bool advance_grapple_pair(const World&w,
    const Rig&ra,const Pose&pa,const Control&ca,Presentation&a,
    const Rig&rb,const Pose&pb,const Control&cb,Presentation&b,
    const PairConstraints&pair)noexcept{
 if(&a==&b||!a.bound||!b.bound||a.fighter==b.fighter||
    a.frame!=b.frame||a.frame==UINT64_MAX||w.frame()!=a.frame+1||
    !valid(ra,pa)||!valid(rb,pb)||!valid(ra,a.physics)||!valid(rb,b.physics)||
    !control_valid(ca)||!control_valid(cb)||ca.floor_y!=cb.floor_y||!pair.count||!valid(ra,rb,pair))return false;
 GrappleState g{};
 Fighter fa{},fb{};
 if(!w.grapple(a.fighter,g)||g.attacker!=a.fighter||g.defender!=b.fighter||
    !w.get(a.fighter,fa)||!w.get(b.fighter,fb))return false;
 auto na=a,nb=b;
 if((!na.held_pair||na.held_partner!=nb.fighter)&&!activate(ra,pa,{},na.physics))return false;
 if((!nb.held_pair||nb.held_partner!=na.fighter)&&!activate(rb,pb,{},nb.physics))return false;
 // The World tick has already advanced hitstop. Its previous value gates
 // this presentation tick, matching the existing single-fighter bridge.
 if(!na.hitstop&&!nb.hitstop&&!step_pair(ra,pa,ca,na.physics,rb,pb,cb,nb.physics,pair))return false;
 na.held_pair=nb.held_pair=true;na.held_partner=nb.fighter;nb.held_partner=na.fighter;na.active=nb.active=true;na.blend=nb.blend=1;
 na.frame=nb.frame=w.frame();na.hitstop=fa.hitstop;nb.hitstop=fb.hitstop;
 a=na;b=nb;return true;
}
bool sample(const Rig&r,const Pose&pose,const Presentation&p,Pose&out)noexcept{
 if(!p.bound||!valid(r,pose)||!valid(r,p.physics)||!scalar(p.blend,0,1))return false;
 if(!p.active){out=pose;return true;}
 return mix_pose(r,pose,p.physics,p.blend,out);
}
} // namespace mtb::fighting::advanced::ragdoll
