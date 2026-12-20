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
void separate(Body&a,Body&b,const Bone&pa,const Bone&pb)noexcept{
 const auto delta=sub(b.transform.position,a.transform.position);
 const float dist=length(delta),penetration=pa.radius+pb.radius-dist,sum=pa.inverse_mass+pb.inverse_mass;
 if(penetration<=0||sum<=0)return;
 const auto dir=unit(delta);
 const float dl=std::min(penetration/sum,CorrectionCap/std::max(pa.inverse_mass,pb.inverse_mass));
 a.transform.position=sub(a.transform.position,mul(dir,dl*pa.inverse_mass));
 b.transform.position=add(b.transform.position,mul(dir,dl*pb.inverse_mass));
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
     !scalar(b.radius,.005f,.5f)||!scalar(b.inverse_mass,0,100)||!scalar(b.inverse_inertia,0,100)||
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
bool step(const Rig&r,const Pose&target,const Control&control,State&s)noexcept{
 if(!valid(r,s)||!valid(r,target)||!scalar(control.drive,0,1)||!scalar(control.floor_y,-100,100))return false;
 auto next=s;
 if(next.asleep){
  bool wake=control.drive>0,contact=false;
  for(std::size_t i=0;i<r.count;++i){
   const auto&desc=r.bones[i];const auto&b=next.bodies[i];
   if(desc.inverse_mass==0&&length(sub(b.transform.position,target.bones[i].position))>.001f)wake=true;
   if(desc.inverse_inertia==0&&std::abs(qdot(b.transform.rotation,target.bones[i].rotation))<.99999f)wake=true;
   if(desc.inverse_mass>0){
    const float separation=b.transform.position.y-control.floor_y-desc.radius;
    if(separation<-.001f)wake=true;
    if(std::abs(separation)<=.001f)contact=true;
   }
  }
  if(!wake&&contact)return true;
  next.asleep=false;next.quiet_ticks=0;
 }
 bool floor_contact=false;
 for(int substep=0;substep<4;++substep){
  std::array<Transform,MaxBones>previous{};
  std::array<float,MaxBones>lambda{};
  for(std::size_t i=0;i<r.count;++i){
   auto&b=next.bodies[i];const auto&desc=r.bones[i];previous[i]=b.transform;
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
  for(int iter=0;iter<8;++iter){
   for(std::size_t i=1;i<r.count;++i){
    const auto parent=r.bones[i].parent;
    solve_distance(next.bodies[parent],next.bodies[i],r.bones[parent],r.bones[i],lambda[i]);
    solve_rotation(next.bodies[parent],next.bodies[i],r.bones[parent],r.bones[i]);
   }
   for(std::size_t i=0;i<r.count;++i)for(std::size_t j=i+1;j<r.count;++j){
    if(r.bones[j].parent!=i)separate(next.bodies[i],next.bodies[j],r.bones[i],r.bones[j]);
   }
   for(std::size_t i=0;i<r.count;++i){
    auto&b=next.bodies[i];const auto&desc=r.bones[i];
    if(desc.inverse_mass>0)b.transform.position.y=std::max(b.transform.position.y,control.floor_y+desc.radius);
   }
  }
  floor_contact=false;
  for(std::size_t i=0;i<r.count;++i){
   auto&b=next.bodies[i];const auto&desc=r.bones[i];
   if(desc.inverse_mass>0){
    b.velocity=cap(mul(sub(b.transform.position,previous[i].position),1/Dt),SpeedCap);
    if(b.transform.position.y<=control.floor_y+desc.radius+.0002f){
     floor_contact=true;
     if(b.velocity.y<0)b.velocity.y=0;
     b.velocity.x*=.8f;b.velocity.z*=.8f;
    }
   }
   if(desc.inverse_inertia>0)b.angular_velocity=cap(mul(rotation_vector(product(b.transform.rotation,inverse(previous[i].rotation))),1/Dt),AngularCap);
  }
  if(!valid(r,next))return false;
 }
 bool quiet=floor_contact&&control.drive==0;
 for(std::size_t i=0;i<r.count;++i){
  const auto&b=next.bodies[i];
  quiet=quiet&&length(b.velocity)<.04f&&length(b.angular_velocity)<.08f;
 }
 next.quiet_ticks=quiet?static_cast<std::uint16_t>(std::min(30,int(next.quiet_ticks)+1)):0;
 if(next.quiet_ticks==30){
  next.asleep=true;
  for(std::size_t i=0;i<r.count;++i){next.bodies[i].velocity={};next.bodies[i].angular_velocity={};}
 }
 s=next;return true;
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
 if(falling(f)&&!p.active){
  if(!activate(r,pose,velocity(f,scale),p.physics))return false;
  p.active=true;p.blend=1;
 }else if(p.active&&!p.hitstop){
  const bool knocked=falling(f);
  if(!step(r,pose,{knocked?.10f:.65f,0},p.physics))return false;
  p.blend=knocked?1.0f:std::max(0.0f,p.blend-1.0f/24.0f);
  if(p.blend<=.00001f){p.blend=0;p.active=false;}
 }
 p.frame=w.frame();p.hitstop=f.hitstop;out=p;return true;
}
bool sample(const Rig&r,const Pose&pose,const Presentation&p,Pose&out)noexcept{
 if(!p.bound||!valid(r,pose)||!valid(r,p.physics)||!scalar(p.blend,0,1))return false;
 if(!p.active){out=pose;return true;}
 return mix_pose(r,pose,p.physics,p.blend,out);
}
} // namespace mtb::fighting::advanced::ragdoll
