#include "secondary_motion.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <algorithm>
#include <cmath>

namespace mtb::editor {
namespace rt=mtbx::character;
namespace {
using Vec=LiveMesh::Vec;
using rt::ik_sub;
using rt::ik_length;
using rt::ik_add_scaled;

Vec collide(Vec p,const CharacterSession& sim,const mtbx::character::CharacterPose& pose,double gap){
 const double s=sim.scale();
 // Capsules track the animated spine, head and thighs, including ragdoll.
 const auto capsule=[&](unsigned a,unsigned b,double radius){
  const auto start=pose.world[a].position;
  const auto axis=ik_sub(pose.world[b].position,start);
  const double t=std::clamp(rt::ik_dot(ik_sub(p,start),axis)/std::max(1.e-9,rt::ik_dot(axis,axis)),0.,1.);
  const auto closest=ik_add_scaled(start,axis,t);
  auto d=ik_sub(p,closest);
  double length=ik_length(d);
  if(length>=radius*s+gap)return;
  if(length<1.e-9){d={0,0,-1};length=1;}
  p=ik_add_scaled(closest,d,(radius*s+gap)/length);
 };
 capsule(1,3,.145);capsule(5,5,.138);capsule(14,15,.105);capsule(18,19,.105);
 const auto& terrain=sim.terrain().heights;
 if(!terrain.empty()){
  const double f=std::clamp(p.z/(.25*s),0.,127.99999);
  const auto i=std::size_t(f);
  p.y=std::max(p.y,std::lerp(terrain[2*i],terrain[2*i+2],f-double(i))+gap);
 }
 for(const auto& box:sim.solids()){
  const auto r=box.rotation;
  auto local=rt::rotate({-r.x,-r.y,-r.z,r.w},ik_sub(p,box.center));
  const auto h=box.half_extent;
  const double x=h.x+gap-std::abs(local.x),y=h.y+gap-std::abs(local.y),z=h.z+gap-std::abs(local.z);
  if(std::min({x,y,z})<=0)continue;
  if(y<=x&&y<=z)local.y=std::copysign(h.y+gap,local.y);
  else if(x<=z)local.x=std::copysign(h.x+gap,local.x);
  else local.z=std::copysign(h.z+gap,local.z);
  p=ik_add_scaled(box.center,rt::rotate(r,local),1);
 }
 return p;
}
}

void SecondaryMotion::bind(const LiveMesh& live){
 particles_.clear();edges_.clear();reset();generation_=live.generation();
 const auto& mesh=*live.source();
 std::vector<unsigned> ids(mesh.positions.size(),~0u);
 std::vector<std::pair<unsigned,unsigned>> links;
 for(const auto& part:mesh.parts){
  if(part.motion==GlbMotion::Fixed||!part.count)continue;
  float low=mesh.max.y(),high=mesh.min.y();
  const unsigned end=part.first+part.count;
  for(unsigned i=part.first;i<end;++i){
   const float y=mesh.positions[mesh.indices[i]].y();
   low=std::min(low,y);high=std::max(high,y);
  }
  // The top band is the seam. Feather its influence towards the free end.
  const bool hair=part.motion==GlbMotion::Hair;
  for(unsigned i=part.first;i<end;++i){
   const auto v=mesh.indices[i];
   if(ids[v]!=~0u)continue;
   const double t=(high-mesh.positions[v].y())/std::max(1.e-6f,high-low);
   const double mobility=std::clamp((t-(hair?.16:.045))*2.,0.,1.);
   ids[v]=unsigned(particles_.size());
   particles_.push_back({v,part.motion,mobility});
  }
  for(unsigned i=part.first;i<end;i+=3)for(unsigned k=0;k<3;++k){
   const auto a=ids[mesh.indices[i+k]],b=ids[mesh.indices[i+(k+1)%3]];
   if(a!=b)links.emplace_back(std::min(a,b),std::max(a,b));
  }
 }
 std::sort(links.begin(),links.end());
 links.erase(std::unique(links.begin(),links.end()),links.end());
 for(auto [a,b]:links)edges_.push_back({a,b,0});
}

bool SecondaryMotion::update(const CharacterSession& sim,const LiveMesh& live,const LiveMesh::Frame& frame){
 if(!live.source())return false;
 if(generation_!=live.generation())bind(live);
 const double s=sim.scale();
 bool restart=tick_<0||scene_!=sim.scene()||sim.tick()<tick_||sim.tick()>tick_+1;
 bool changed=false;
 for(auto& p:particles_){
  Vec target;
  if(!live.position(p.vertex,frame.pose,frame.weights,target))return false;
  const double distance=ik_length(ik_sub(p.target,target));
  changed|=distance>1.e-7*s;
  restart|=distance>.5*s;
  p.target=target;
 }
 if(!restart&&tick_==sim.tick()&&!changed)return true;
 if(restart||tick_==sim.tick()){
  for(auto& p:particles_)p.position=p.previous=p.target;
  tick_=sim.tick();scene_=sim.scene();return true;
 }
 tick_=sim.tick();
 const double time=tick_*rt::physics_step;
 for(auto& p:particles_){
  const bool hair=p.kind==GlbMotion::Hair;
  const Vec velocity=ik_sub(p.position,p.previous);
  p.previous=p.position;
  if(p.mobility==0){p.position=p.target;continue;}
  // Verlet integration, gravity and a mild lateral gust.
  p.position=ik_add_scaled(p.position,velocity,hair?.945:.965);
  const Vec force{(hair?4.:2.8)*std::sin(3*time+1.4*p.mobility),-9.81,-1.5*std::cos(time*2)};
  p.position=ik_add_scaled(p.position,force,rt::physics_step*rt::physics_step*s*p.mobility);
  p.position=ik_add_scaled(p.position,ik_sub(p.target,p.position),1-(hair?.97:.985)*p.mobility);
 }
 for(auto& edge:edges_)
  edge.length=ik_length(ik_sub(particles_[edge.a].target,particles_[edge.b].target));
 for(int iteration=0;iteration<5;++iteration){
  for(const auto& edge:edges_){
   auto& a=particles_[edge.a];auto& b=particles_[edge.b];
   const auto d=ik_sub(b.position,a.position);
   const double length=ik_length(d),mass=a.mobility+b.mobility;
   if(mass==0||length<1.e-9)continue;
   const double correction=(length-edge.length)/(length*mass);
   a.position=ik_add_scaled(a.position,d,a.mobility*correction);
   b.position=ik_add_scaled(b.position,d,-b.mobility*correction);
  }
  for(auto& p:particles_)if(p.mobility>0){
   const auto offset=ik_sub(p.position,p.target);
   const double distance=ik_length(offset);
   const double limit=s*p.mobility*(p.kind==GlbMotion::Hair?.24:.37);
   if(distance>limit)p.position=ik_add_scaled(p.target,offset,limit/distance);
   p.position=collide(p.position,sim,frame.pose,.006*s);
   if(!rt::finite_vec3(p.position))return false;
  }
 }
 return true;
}

void SecondaryMotion::apply(std::vector<Vec>& points)const{
 for(const auto& p:particles_)if(p.vertex<points.size())points[p.vertex]=p.position;
}
}
