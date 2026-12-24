#include "mtbx/character/ragdoll.hpp"
#include "collision_3d.hpp"
#include "generated_pose.hpp"
#include "limb_targets.hpp"
#include <algorithm>
#include <utility>

namespace mtbx::character {
namespace {
using namespace detail;
constexpr double gravity=9.81;
constexpr int substeps=4;
constexpr double dt=physics_step/substeps;
constexpr double fraction=1.0/substeps;
constexpr double clearance=1e-6;

Quaternion interpolate(Quaternion a,Quaternion b,double t) {
 if(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w<0) b={-b.x,-b.y,-b.z,-b.w};
 return normalized({std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),
                    std::lerp(a.z,b.z,t),std::lerp(a.w,b.w,t)});
}

bool move_particle(World3D world,double time,Vec& p,Vec v,double radius) {
 double left=fraction;
 auto movement=scaled(v,physics_step);
 for(int pass=0;pass<6&&left>0;++pass) {
  Hit hit;
  if(!sweep(world,time,left,p,0,radius,scaled(movement,left),hit)) return false;
  p=ik_add_scaled(p,movement,left*hit.time);
  if(!hit.object) return true;
  const auto relative=ik_sub(movement,hit.object->displacement);
  movement=ik_add_scaled(movement,hit.normal,-ik_dot(relative,hit.normal));
  time+=left*hit.time;
  left*=1-hit.time;
 }
 return left<=1e-10;
}

const Solid3D* find_support(World3D world,std::uint64_t id) {
 for(const auto& box:world) if(box.id==id) return &box;
 return nullptr;
}

bool room(World3D world,const CharacterBody& body,double time) {
 const auto bottom=add(body.feet,{0,body.radius,0});
 for(const auto& box:world) {
  const auto s=separate(box,time,bottom,body.height-2*body.radius,body.radius);
  if(s.gap < -1e-7||!std::isfinite(s.gap)) return false;
  if(box.id==body.support&&(s.normal.y<.99999||s.gap>1e-7)) return false;
 }
 return true;
}
}

bool Ragdoll::start(const procgen::CharacterRig& rig,const CharacterPose& input,Vec velocity) {
 if(!finite_vec3(velocity)||rig.joints.size()<22||input.world.size()!=rig.joints.size()||
    input.skinning.size()!=rig.joints.size()) return false;
 // Validate the canonical chain layout before using its particle indices.
 constexpr std::array<int,22> parents{-1,0,1,2,3,4,3,6,7,8,3,10,11,12,1,14,15,16,1,18,19,20};
 CharacterBody standing;
 LocomotionFrame idle;
 if(!sample_body_gait(rig,standing,Gait::Idle,0,0,idle)) return false;
 Ragdoll next;
 next.rig_=rig;
 next.pose_=input;
 const auto& joints=rig.joints;
 const double scale=joints[1].bind_position.y/.92;
 next.radius_={0,.21,.18,.265,.085,.238,.09,.071,.05,.185,.09,.071,.05,.185,
               .09,.094,.067,.111,.09,.094,.067,.111};
 next.weight_={0,.2,.3,.2,.6,.4,.5,.8,1,1,.5,.8,1,1,.4,.55,.9,.9,.4,.55,.9,.9};
 for(std::size_t i=0;i<joints.size();++i) {
  const auto& joint=input.world[i];
  const auto q=joint.rotation;
  const double n=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
  if(!finite_vec3(joint.position)||!std::isfinite(n)||std::abs(n-1)>1e-6) return false;
  if(i>=parents.size()) continue;
  if(joints[i].parent!=parents[i]) return false;
  next.positions_[i]=joint.position;
  next.velocities_[i]=velocity;
  next.radius_[i]*=scale;
 }
 const auto link=[&](std::size_t a,std::size_t b,double minimum=1.) {
  const double length=ik_length(ik_sub(joints[a].bind_position,joints[b].bind_position));
  next.constraints_.push_back({a,b,length*minimum,length});
 };
 for(std::size_t i=2;i<parents.size();++i) {
  const auto parent=static_cast<std::size_t>(parents[i]);
  link(parent,i);
  const double length=next.constraints_.back().maximum;
  if(length<1e-6||std::abs(ik_length(ik_sub(next.positions_[i],next.positions_[parent]))-length)>1e-5)
   return false;
 }
 // Brace the pelvis and rib cage. Distance ranges across hinges bound
 // flexion without freezing the elbows, knees or spine.
 link(14,18);link(6,10);link(14,2);link(18,2);link(6,4);link(10,4);
 link(6,2);link(10,2);link(1,3,.97);link(3,5,.91);
 // Limit bending across the chest-neck junction as well as within the neck.
 link(2,4,.94);link(1,4,.96);link(2,5,.90);link(1,5,.90);
 link(14,6,.86);link(18,10,.86);
 for(std::size_t side:{0U,4U}) {
  link(6+side,8+side,.29);link(7+side,9+side,.77);
  link(14+side,16+side,.48);link(3,15+side,.61);link(15+side,17+side,.87);
 }
 next.body_.height*=scale;
 next.body_.radius*=scale;
 next.state_=RagdollState::Falling;
 *this=std::move(next);
 return true;
}

bool Ragdoll::impact(std::size_t joint,Vec delta) {
 if((state_!=RagdollState::Resting&&state_!=RagdollState::Falling)||
    !joint||joint>=positions_.size()||!finite_vec3(delta)) return false;
 const auto velocity=add(velocities_[joint],delta);
 if(!finite_vec3(velocity)) return false;
 velocities_[joint]=velocity;
 quiet_=0;
 state_=RagdollState::Falling;
 return true;
}

bool Ragdoll::simulate(World3D world) {
 auto& p=positions_;
 bool supported=false;
 double fastest=0;
 for(int sub=0;sub<substeps;++sub) {
  const double time=sub*fraction;
  const auto previous=p;
  Vec floor_velocity{};
  for(std::size_t i=1;i<p.size();++i) {
   auto& v=velocities_[i];
   v.y-=gravity*dt;
   // A rendered pose may start with a contact shell marginally in the floor.
   for(const auto& box:world) {
    const auto s=separate(box,time,p[i],0,radius_[i]);
    if(s.gap < -radius_[i]*.5) return false;
    if(s.gap<0) p[i]=ik_add_scaled(p[i],s.normal,clearance-s.gap);
   }
   if(!move_particle(world,time,p[i],v,radius_[i])) return false;
  }
  const auto constrain=[&](std::size_t a,std::size_t b,double low,double high) {
   const auto diff=ik_sub(p[b],p[a]);
   const double dist=ik_length(diff);
   if(dist<1e-10||(dist>=low&&dist<=high)) return;
   const double correction=(dist-std::clamp(dist,low,high))/(dist*(weight_[a]+weight_[b]));
   p[a]=ik_add_scaled(p[a],diff,weight_[a]*correction);
   p[b]=ik_add_scaled(p[b],diff,-weight_[b]*correction);
  };
  for(int pass=0;pass<12;++pass) {
   for(const auto& c:constraints_) constrain(c.a,c.b,c.minimum,c.maximum);
   // Separate non-neighbouring arms, legs and torso particles.
   for(std::size_t i=6;i<p.size();++i) for(std::size_t j=1;j<i;++j) {
    if((j>=6&&(i-6)/4==(j-6)/4)||i==6||i==10||i==14||i==18) continue;
    constrain(i,j,(radius_[i]+radius_[j])*.82,HUGE_VAL);
   }
   for(std::size_t i=1;i<p.size();++i) for(const auto& box:world) {
    const auto s=separate(box,time+fraction,p[i],0,radius_[i]);
    if(s.gap<clearance) p[i]=ik_add_scaled(p[i],s.normal,clearance-s.gap);
   }
  }
  for(std::size_t i=1;i<p.size();++i) {
   auto v=scaled(ik_sub(p[i],previous[i]),.995/dt);
   Vec surface{};
   for(const auto& box:world) {
    const auto s=separate(box,time+fraction,p[i],0,radius_[i]);
    if(s.gap < -1e-7) return false;
    if(s.gap>.0002) continue;
    surface=scaled(box.displacement,1/physics_step);
    const auto relative=ik_sub(v,surface);
    const double normal=ik_dot(relative,s.normal);
    const auto tangent=ik_add_scaled(relative,s.normal,-normal);
    v=ik_add_scaled(add(surface,scaled(tangent,.76)),s.normal,std::max(0.,normal));
    if(s.normal.y>.7) { supported=true;floor_velocity=surface; }
   }
   if(!finite_vec3(v)) return false;
   velocities_[i]=v;
  }
  for(std::size_t i=1;i<p.size();++i)
   fastest=std::max(fastest,ik_length(ik_sub(velocities_[i],floor_velocity)));
 }
 quiet_=supported&&fastest<.18?std::min(quiet_+1,12U):0;
 state_=quiet_==12?RagdollState::Resting:RagdollState::Falling;
 return rebuild()&&resolve_pose(world);
}

// Re-evaluate FK from world orientations. This makes bind lengths exact
// after the iterative solve, and propagates rotations through the fingers.
bool Ragdoll::construct(const Rotations& rotations,Vec pelvis) {
 std::vector<LocalJointTransform> local;
 const auto root=ik_sub(pelvis,rotate(rotations[0],rig_.joints[1].bind_position));
 if(!detail::build_local_pose(rig_,std::vector<JointLocalRotation>(rig_.joints.size()),{root},local))
  return false;
 local[0].rotation=rotations[0];
 for(std::size_t i=1;i<rotations.size();++i) {
  const auto parent=static_cast<std::size_t>(rig_.joints[i].parent);
  local[i].rotation=normalized(multiply(conjugate(rotations[parent]),rotations[i]));
 }
 return detail::solve_limb_targets(rig_,local,{},pose_);
}

bool Ragdoll::rebuild() {
 Rotations rotations{};
 const auto& p=positions_;
 for(std::size_t i=0;i<rotations.size();++i) rotations[i]=pose_.world[i].rotation;
 for(std::size_t i=1;i<rotations.size();++i) {
  if(i==5||i==9||i==13||i==17||i==21) {
   rotations[i]=rotations[i-1];
   continue;
  }
  const auto bind=ik_sub(rig_.joints[i+1].bind_position,rig_.joints[i].bind_position);
  const auto dir=ik_sub(p[i+1],p[i]);
  if(!aim(rotations[i],rotate(rotations[i],bind),dir,rotations[i])) return false;
  if(i==1||i==3) {
   const auto across=i==1?ik_sub(p[18],p[14]):ik_sub(p[10],p[6]);
   const auto right=ik_add_scaled(across,dir,-ik_dot(across,dir)/ik_dot(dir,dir));
   if(!aim(rotations[i],rotate(rotations[i],{1,0,0}),right,rotations[i])) return false;
  }
 }
 return construct(rotations,p[1]);
}

// Exact FK can put a joint a few millimetres past its particle after
// impact. Translate the whole pose to preserve lengths and skin transforms.
// The hand shells include the full finger reach.
bool Ragdoll::resolve_pose(World3D world) {
 Vec shift{};
 for(int pass=0;pass<6;++pass) {
  bool clear=true;
  for(std::size_t i=1;i<radius_.size();++i) for(const auto& box:world) {
   const auto p=add(pose_.world[i].position,shift);
   const auto s=separate(box,1,p,0,radius_[i]);
   if(s.gap < -1e-7) {
    shift=ik_add_scaled(shift,s.normal,clearance-s.gap);
    clear=false;
   }
  }
  if(ik_length(shift)>.1*body_.height) return false;
  if(clear) {
   for(auto& joint:pose_.world) joint.position=add(joint.position,shift);
   for(auto& joint:pose_.skinning) joint.translation=add(joint.translation,shift);
   return true;
  }
 }
 return false;
}

bool Ragdoll::advance(World3D world) {
 if(!valid_world(world)||state_==RagdollState::Inactive||state_==RagdollState::Recovered) return false;
 auto next=*this;
 const bool ok=state_==RagdollState::Recovering?next.rise(world):next.simulate(world);
 if(!ok) return false;
 *this=std::move(next);
 return true;
}

bool Ragdoll::recover(World3D world,double heading) {
 if(state_!=RagdollState::Resting||!valid_world(world)||!std::isfinite(heading)) return false;
 const auto pelvis=positions_[1];
 Hit hit;
 const Vec down{0,-body_.height,0};
 if(!sweep(world,0,0,pelvis,0,.01,down,hit)||!hit.object||hit.normal.y<.99999) return false;
 auto target=body_;
 target.feet=ik_add_scaled(pelvis,down,hit.time);
 target.feet.y-=.01;
 target.support=hit.object->id;
 LocomotionFrame idle;
 if(!room(world,target,0)||!sample_body_gait(rig_,target,Gait::Idle,heading,0,idle)) return false;
 auto candidate=*this;
 for(std::size_t i=0;i<from_.size();++i) {
  candidate.from_[i]=pose_.world[i].rotation;
  candidate.to_[i]=idle.pose.world[i].rotation;
 }
 candidate.start_height_=pose_.world[1].position.y-target.feet.y;
 candidate.end_height_=idle.pose.world[1].position.y-target.feet.y;
 candidate.body_=target;
 candidate.tick_=0;
 candidate.state_=RagdollState::Recovering;
 // Validate the full rise against the current scene before leaving rest.
 std::vector<Solid3D> frozen(world.begin(),world.end());
 for(auto& box:frozen) box.displacement={};
 auto trial=candidate;
 for(unsigned i=0;i<recovery_ticks;++i) if(!trial.rise(frozen)) return false;
 *this=std::move(candidate);
 return true;
}

bool Ragdoll::rise(World3D world) {
 const auto* support=find_support(world,body_.support);
 if(!support||!room(world,body_,0)) return false;
 const auto bottom=add(body_.feet,{0,body_.radius,0});
 Hit hit;
 if(!sweep(world,0,1,bottom,body_.height-2*body_.radius,body_.radius,support->displacement,hit)||
    hit.object) return false;
 body_.feet=add(body_.feet,support->displacement);
 if(!room(world,body_,1)) return false;
 const double t=static_cast<double>(++tick_)/recovery_ticks;
 const double u=t*t*(3-2*t);
 Rotations rotations;
 for(std::size_t i=0;i<rotations.size();++i) rotations[i]=interpolate(from_[i],to_[i],u);
 auto pelvis=add(body_.feet,{0,std::lerp(start_height_,end_height_,u),0});
 if(!construct(rotations,pelvis)) return false;
 // Raise the pelvis just enough for folded limbs to clear the support.
 double lift=0;
 for(std::size_t i=1;i<rotations.size();++i)
  lift=std::max(lift,body_.feet.y+radius_[i]-pose_.world[i].position.y);
 if(lift>0) {
  pelvis.y+=lift;
  if(!construct(rotations,pelvis)) return false;
 }
 if(!resolve_pose(world)) return false;
 if(tick_==recovery_ticks&&ik_length(ik_sub(pose_.world[1].position,pelvis))>1e-6) return false;
 if(tick_==recovery_ticks) state_=RagdollState::Recovered;
 return true;
}
}
