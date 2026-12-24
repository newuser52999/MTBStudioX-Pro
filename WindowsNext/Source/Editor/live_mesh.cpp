#include "live_mesh.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <QHash>
#include <QQuaternion>
#include <algorithm>
#include <atomic>
#include <cmath>

namespace mtb::editor {
namespace rt=mtbx::character;
namespace {
using Vec=LiveMesh::Vec;
using Rig=mtbx::procgen::CharacterRig;
QVector3D qt(Vec p){return {float(p.x),float(p.y),float(p.z)};}
Vec vec(QVector3D p){return {p.x(),p.y(),p.z()};}

// Canonical names take priority. Also accept common humanoid and Mixamo
// names, where "LeftLeg" is the shin and "LeftArm" the upper arm.
QString key(QString name){
 return name.section(':',-1).toLower().remove('_').remove('-').remove(' ').remove('.').remove("mixamorig");
}
QHash<QString,int> joint_names(const Rig& rig){
 QHash<QString,int> map{{"hips",1},{"spine1",2},{"spine2",3},{"upperchest",3}};
 for(std::size_t i=0;i<rig.joints.size();++i)map.insert(key(QString::fromStdString(rig.joints[i].name)),int(i));
 for(int i:{0,1}){
  const QString side=i?"right":"left",suffix=i?"r":"l";
  const auto add=[&](QString name,int joint){
   map.insert(side+name,joint+4*i);map.insert(name+suffix,joint+4*i);
  };
  add("arm",6);add("upperarm",6);add("forearm",7);add("lowerarm",7);
  add("wrist",8);add("hand",9);add("upleg",14);add("upperleg",14);
  add("thigh",14);add("leg",15);add("lowerleg",15);add("calf",15);
  add("foot",17);add("toebase",17);add("toes",17);
 }
 return map;
}

struct Segment {
 QVector3D start,axis;
 QQuaternion rotation;
 float stretch=1;
 // Scale along the bone without also scaling the limb's thickness.
 Vec fit(QVector3D p)const{
  const auto delta=p-start;
  return vec(rotation.rotatedVector(delta+axis*((stretch-1)*QVector3D::dotProduct(delta,axis))));
 }
};
constexpr std::array<int,22> tip{1,2,3,4,5,-1,7,8,9,-1,11,12,13,-1,15,16,17,-1,19,20,21,-1};

rt::SkinInfluence automatic(QVector3D p,const std::vector<QVector3D>& rest,float height){
 // Approximate a Y-up humanoid in a T pose. Blend the two nearest bone
 // segments through the joint, using a narrow transition near the seam.
 std::array<float,2> distances{1.e20f,1.e20f};
 rt::SkinInfluence result;
 for(std::size_t j=1;j<tip.size();++j){
  if(j==16||j==20)continue;
  const auto axis=tip[j]<0?QVector3D{}:rest[std::size_t(tip[j])]-rest[j];
  const float t=axis.isNull()?0:std::clamp(QVector3D::dotProduct(p-rest[j],axis)/axis.lengthSquared(),0.f,1.f);
  const float d=(p-rest[j]-axis*t).length();
  if(d>=distances[1])continue;
  distances[1]=d;result.joints[1]=std::uint16_t(j);
  if(d<distances[0]){
   std::swap(distances[0],distances[1]);std::swap(result.joints[0],result.joints[1]);
  }
 }
 result.weights[1]=std::max(0.f,.5f-(distances[1]-distances[0])/(.09f*height));
 result.weights[0]=1-result.weights[1];
 return result;
}
}

bool LiveMesh::bind(std::shared_ptr<const GlbMesh> mesh,const CharacterSession& session){
 source_.reset();vertices_.clear();status_.clear();bindings_.clear();morphs_.clear();
 const auto fail=[&](QString message){status_=message;vertices_.clear();return false;};
 if(!mesh||mesh->empty()||session.rig().joints.size()!=52)return false;
 if(mesh->positions.size()>200000||mesh->triangles()>400000)
  return fail("Live preview limit is 200k vertices and 400k triangles.");
 if(mesh->indices.size()%3||mesh->colors.size()!=mesh->triangles()||
    (!mesh->skin.empty()&&mesh->skin.size()!=mesh->positions.size())||
    std::any_of(mesh->indices.begin(),mesh->indices.end(),[&](unsigned i){return i>=mesh->positions.size();}))
  return fail("Incomplete GLB geometry.");
 const float span=mesh->max.y()-mesh->min.y();
 if(!std::isfinite(span)||span<1.e-6f)return fail("Mesh needs a nonzero vertical extent.");
 const auto& rig=session.rig();
 const auto names=joint_names(rig);
 const float height=float(1.8*session.scale());
 std::vector<int> ids;
 std::vector<QVector3D> rest;
 std::vector<bool> found(rig.joints.size());
 for(const auto& j:rig.joints)rest.push_back(qt(j.bind_position));
 for(const auto& node:mesh->nodes)ids.push_back(names.value(key(node.name),-1));
 // Mixamo's shoulder is a clavicle. Prefer the upper-arm joint and
 // use the foot rather than the toe as the horizontal shoe anchor.
 const auto assign=[&](bool secondary){
  for(std::size_t i=0;i<ids.size();++i){
   if(ids[i]<0)continue;
   const auto name=key(mesh->nodes[i].name);
   if((name.contains("toe")||name.contains("shoulder"))!=secondary)continue;
   const auto j=std::size_t(ids[i]);
   if(secondary&&found[j])continue;
   rest[j]=mesh->nodes[i].pivot;found[j]=true;
  }
 };
 if(!mesh->skin.empty()){assign(false);assign(true);}
 const bool turn=(found[14]&&found[18]&&rest[14].x()>rest[18].x())||
                 (found[6]&&found[10]&&rest[6].x()>rest[10].x());
 QVector3D origin=found[1]?rest[1]:(mesh->min+mesh->max)*.5f;
 origin.setY(mesh->min.y());
 const auto fit=[&](QVector3D p){
  p=(p-origin)*(height/span);
  return turn?QVector3D(-p.x(),p.y(),-p.z()):p;
 };
 for(std::size_t j=0;j<rest.size();++j)if(found[j])rest[j]=fit(rest[j]);
 for(std::size_t side:{0U,4U}){
  const auto arm=6+side,foot=17+side;
  if(mesh->skin.empty()){
   for(std::size_t k=1;k<=3;++k)
    rest[arm+k]=rest[arm]+QVector3D((side?1.f:-1.f)*height*float(k==1?.17:k==2?.29:.35),0,0);
  }else if(!found[arm+2]&&found[arm+1]&&found[arm+3]){
   rest[arm+2]=rest[arm+1]*.35f+rest[arm+3]*.65f;
  }
  rest[foot].setY(0);
  if(!found[foot-1])rest[foot-1]=rest[foot]+QVector3D(0,height*.041f,0);
 }
 std::vector<Segment> segments(rest.size());
 for(std::size_t j=0;j<rest.size();++j){
  auto& seg=segments[j];seg.start=rest[j];
  if(j>=tip.size()||tip[j]<0)continue;
  const auto end=std::size_t(tip[j]);
  const auto from=rest[end]-rest[j];
  const auto to=qt(rt::ik_sub(rig.joints[end].bind_position,rig.joints[j].bind_position));
  if(from.length()<.001f*height)continue;
  seg.axis=from.normalized();
  seg.rotation=QQuaternion::rotationTo(from,to);
  seg.stretch=std::clamp(to.length()/from.length(),.25f,4.f);
 }
 // Hands have no single child axis. Continue the wrist basis, e.g. when
 // a horizontal T-pose arm maps to MTB's diagonal bind arm.
 for(std::size_t hand:{9U,13U}){
  const auto start=segments[hand].start;
  segments[hand]=segments[hand-1];
  segments[hand].start=start;
 }
 const auto shoe=rt::foot_radius_ratio*rig.joints[1].bind_position.y;
 // Calibrate against the actual neutral standing pose. Its pelvis includes
 // the shoe radius and knee compression. Keep sole-to-crown height in metres.
 rt::LocomotionFrame idle;
 if(!rt::sample_body_gait(rig,{},rt::Gait::Idle,0,0,idle))return fail("No neutral stance.");
 const double lift=idle.motion.translation.y-idle.feet[0].sole.y;
 bool guessed=false;
 vertices_.resize(mesh->positions.size());
 for(std::size_t i=0;i<vertices_.size();++i){
  auto& v=vertices_[i];
  const auto point=fit(mesh->positions[i]);
  if(mesh->skin.empty()||mesh->skin[i].weights==std::array<float,4>{}){
   v.skin=automatic(point,rest,height);guessed=true;
  }else{
   const auto& sk=mesh->skin[i];
   for(std::size_t k=0;k<4;++k){
    if(!sk.weights[k])continue;
    int id=sk.nodes[k];
    // Helpers such as twist joints inherit the nearest mapped ancestor.
    for(int depth=0;id>=0;++depth){
     if(std::size_t(id)>=ids.size()||depth>64)return fail("Invalid skin hierarchy.");
     if(ids[std::size_t(id)]>=0)break;
     id=mesh->nodes[std::size_t(id)].parent;
    }
    if(id<0)return fail("Unmapped GLB joint: "+mesh->nodes[sk.nodes[k]].name);
    v.skin.joints[k]=std::uint16_t(ids[std::size_t(id)]);
    v.skin.weights[k]=sk.weights[k];
   }
  }
  for(std::size_t k=0;k<4;++k){
   if(!v.skin.weights[k])continue;
   const auto j=v.skin.joints[k];
   auto& delta=v.offsets[k];
   delta=segments[j].fit(point);
   // The IK foot origin is above the sole. Keep the sole in the foot's
   // local frame so that it tilts with the slope and the climbing wall.
   if(j==17||j==21)delta.y-=shoe;
   if(j>=3&&j<=5){
    const double t=std::clamp((point.y()/double(height)-.72)/.12,0.,1.);
    delta.y=std::lerp(delta.y,point.y()-rig.joints[j].bind_position.y-lift,t);
   }
   if(!rt::finite_vec3(delta)||rt::ik_length(delta)>10*height)return fail("Mesh dimensions do not fit the live skeleton.");
  }
 }
 units_=height/span;
 const auto facing=turn?QQuaternion::fromAxisAndAngle(0,1,0,180):QQuaternion{};
 for(std::size_t i=0;i<ids.size();++i){
  const auto j=ids[i];
  const auto axes=j<0?facing:segments[std::size_t(j)].rotation*facing;
  const auto& matrix=mesh->nodes[i].world;
  QMatrix3x3 basis;
  for(int c=0;c<3;++c){
   const auto axis=matrix.column(c).toVector3D().normalized();
   for(int r=0;r<3;++r)basis(r,c)=axis[r];
  }
  bindings_.push_back({j,axes*QQuaternion::fromRotationMatrix(basis).normalized(),axes});
 }
 // Displacement vectors use the same bone-space fitting as the base
 // positions but exclude pivot translations and sole offsets.
 unsigned count=0;
 for(const auto& shape:mesh->morphs)for(const auto& d:shape.deltas){
  if(d.vertex>=vertices_.size()||count>=2000000)return fail("Invalid morph range.");
  ++vertices_[d.vertex].count;++count;
 }
 morphs_.resize(count);
 unsigned first=0;
 for(auto& v:vertices_){v.first=first;first+=v.count;v.count=0;}
 for(unsigned target=0;target<mesh->morphs.size();++target){
  const auto& shape=mesh->morphs[target];
  for(const auto& d:shape.deltas){
   auto& v=vertices_[d.vertex];
   const auto delta=facing.rotatedVector(d.displacement)*units_;
   if(!std::isfinite(delta.length())||delta.length()>height*10)return fail("Invalid morph dimensions.");
   auto& entry=morphs_[v.first+v.count++];
   entry.target=target;
   for(std::size_t k=0;k<4;++k){
    if(!v.skin.weights[k])continue;
    const auto j=v.skin.joints[k];
    const auto& segment=segments[j];
    auto offset=qt(segment.fit(segment.start+delta));
    if(j>=3&&j<=5){
     const float t=std::clamp((fit(mesh->positions[d.vertex]).y()/height-.72f)/.12f,0.f,1.f);
     offset.setY(std::lerp(offset.y(),delta.y(),t));
    }
    entry.offsets[k]=offset;
   }
  }
 }
 status_=mesh->skin.empty()?"Auto-fit":guessed?"Skin + auto-fit":"GLB skin";
 static std::atomic_uint64_t serial{0};
 generation_=++serial;
 source_=std::move(mesh);
 return true;
}

bool LiveMesh::position(unsigned index,const rt::CharacterPose& pose,std::span<const float> weights,Vec& point)const{
 if(!source_||index>=vertices_.size()||pose.world.size()!=52||
    (!weights.empty()&&weights.size()!=source_->morphs.size()))return false;
 const auto& v=vertices_[index];
 auto offsets=v.offsets;
 for(unsigned i=0;i<v.count;++i){
  const auto& d=morphs_[v.first+i];
  const float weight=weights.empty()?source_->morphs[d.target].weight:weights[d.target];
  if(!std::isfinite(weight))return false;
  if(weight==0)continue;
  for(unsigned k=0;k<4;++k)offsets[k]=rt::ik_add_scaled(offsets[k],vec(d.offsets[k]),weight);
 }
 point={};
 for(std::size_t k=0;k<4;++k){
  if(!v.skin.weights[k])continue;
  const auto& joint=pose.world[v.skin.joints[k]];
  const auto o=offsets[k];
  const Vec offset{o.x*joint.scale.x,o.y*joint.scale.y,o.z*joint.scale.z};
  const auto moved=rt::ik_add_scaled(joint.position,rt::rotate(joint.rotation,offset),1);
  point=rt::ik_add_scaled(point,moved,v.skin.weights[k]);
 }
 return rt::finite_vec3(point);
}

bool LiveMesh::deform(const rt::CharacterPose& pose,std::vector<Vec>& output,std::span<const float> weights)const{
 if(!source_)return false;
 output.resize(vertices_.size());
 for(unsigned i=0;i<vertices_.size();++i)if(!position(i,pose,weights,output[i]))return false;
 return true;
}
}
