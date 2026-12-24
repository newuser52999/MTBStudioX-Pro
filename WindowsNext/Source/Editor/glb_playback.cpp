#include "live_mesh.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <algorithm>
#include <cmath>

namespace mtb::editor {
namespace rt=mtbx::character;

std::vector<float> GlbChannel::sample(double seconds)const{
 if(times.empty()||!std::isfinite(seconds))return {};
 const auto end=std::upper_bound(times.begin(),times.end(),seconds);
 const auto a=end==times.begin()?0:std::size_t(end-times.begin()-1);
 const auto b=std::min(a+1,times.size()-1);
 const bool cubic=interpolation==GlbInterpolation::Cubic;
 const auto key=[&](std::size_t i){return values.data()+(cubic?3*i+1:i)*width;};
 const auto* left=key(a);
 const auto* right=key(b);
 const float span=times[b]-times[a];
 const auto t=span>0?std::clamp(float((seconds-times[a])/span),0.f,1.f):0.f;
 const auto rotation=[](const float* p){return QQuaternion(p[3],p[0],p[1],p[2]).normalized();};
 if(path==GlbPath::Rotation&&interpolation==GlbInterpolation::Linear){
  const auto q=QQuaternion::slerp(rotation(left),rotation(right),t).normalized();
  return {q.x(),q.y(),q.z(),q.scalar()};
 }
 std::vector<float> result(width);
 for(std::size_t i=0;i<width;++i){
  if(cubic){
   // glTF stores derivatives per second, with incoming/value/outgoing triples.
   const float s=1-t;
   result[i]=(1+2*t)*s*s*left[i]+t*s*s*span*left[width+i]
            +(1+2*s)*t*t*right[i]-s*t*t*span*(right-width)[i];
  }else result[i]=interpolation==GlbInterpolation::Step?left[i]:std::lerp(left[i],right[i],t);
  if(!std::isfinite(result[i]))return {};
 }
 if(path==GlbPath::Rotation){
  const auto q=rotation(result.data());
  if(q.isNull())return {};
  return {q.x(),q.y(),q.z(),q.scalar()};
 }
 return result;
}

namespace {
using Vec=LiveMesh::Vec;
rt::Quaternion quaternion(QQuaternion q){
 return rt::normalized({q.x(),q.y(),q.z(),q.scalar()});
}
rt::Quaternion inverse(rt::Quaternion q){return {-q.x,-q.y,-q.z,q.w};}
Vec product(Vec a,Vec b){return {a.x*b.x,a.y*b.y,a.z*b.z};}
struct Change {
 rt::Quaternion rotation;
 Vec translation{},scale{1,1,1};
};
}

bool LiveMesh::evaluate(const CharacterSession& session,const Playback& playback,Frame& frame)const{
 if(!source_||session.pose().world.size()!=52)return false;
 frame.pose=session.pose();
 frame.weights.clear();
 for(const auto& shape:source_->morphs)frame.weights.push_back(shape.weight);
 std::array<Change,52> changes{};
 if(playback.clip>=0){
  if(std::size_t(playback.clip)>=source_->clips.size())return false;
  for(const auto& track:source_->clips[std::size_t(playback.clip)].channels){
   const auto& node=source_->nodes[track.node];
   const auto v=track.sample(playback.seconds);
   if(v.size()!=track.width)return false;
   if(track.path==GlbPath::Weights){
    std::copy(v.begin(),v.end(),frame.weights.data()+node.first_morph);
    continue;
   }
   const auto& map=bindings_[track.node];
   if(map.joint<=0||session.ragdoll())continue;
   auto& change=changes[std::size_t(map.joint)];
   if(track.path==GlbPath::Rotation){
    const auto relative=node.rotation.conjugated()*QQuaternion(v[3],v[0],v[1],v[2]);
    change.rotation=quaternion(map.basis*relative*map.basis.conjugated());
   }else if(track.path==GlbPath::Translation){
    const auto t=QVector3D(v[0],v[1],v[2])-node.translation;
    const auto world=node.parent<0?t:source_->nodes[std::size_t(node.parent)].world.mapVector(t);
    const auto delta=map.axes.rotatedVector(world)*units_;
    change.translation={delta.x(),delta.y(),delta.z()};
    if(!rt::finite_vec3(change.translation)||delta.length()>10*session.scale())return false;
   }else{
    if(node.scale.x()==0||node.scale.y()==0||node.scale.z()==0)return false;
    change.scale={v[0]/node.scale.x(),v[1]/node.scale.y(),v[2]/node.scale.z()};
    if(!rt::finite_vec3(change.scale))return false;
   }
  }
 }
 for(std::size_t i=0;i<frame.weights.size();++i){
  if(i<playback.overrides.size()&&playback.overrides[i])frame.weights[i]=*playback.overrides[i];
  if(!std::isfinite(frame.weights[i]))return false;
 }
 if(session.ragdoll()||playback.clip<0)return true;

 // Apply bind-relative joint channels in hierarchy order. Movement and
 // pelvis translation stay with physics. Retain solved chains verbatim for
 // planted feet and climbing contacts, including their surface orientation.
 const auto& base=session.pose().world;
 const auto& joints=session.rig().joints;
 const bool climb=session.scene()==CharacterSession::Scene::Climb;
 for(std::size_t i=1;i<base.size();++i){
  if(i>=14&&i<22&&(climb||session.animation().feet[(i-14)/4].planted))continue;
  if(climb&&i>=6&&i<14)continue;
  const auto parent=std::size_t(joints[i].parent);
  const auto& anchor=frame.pose.world[parent];
  auto& joint=frame.pose.world[i];
  const auto& change=changes[i];
  const auto old=inverse(base[parent].rotation);
  const auto inherited=rt::multiply(anchor.rotation,old);
  const auto local=rt::rotate(old,rt::ik_sub(base[i].position,base[parent].position));
  if(i!=1){
   const auto animated=rt::ik_add_scaled(local,change.translation,1);
   joint.position=rt::ik_add_scaled(anchor.position,rt::rotate(anchor.rotation,product(animated,anchor.scale)),1);
  }
  joint.rotation=rt::normalized(rt::multiply(inherited,rt::multiply(base[i].rotation,change.rotation)));
  joint.scale=product(anchor.scale,change.scale);
  if(!rt::finite_vec3(joint.position)||!rt::finite_vec3(joint.scale)||rt::ik_length(joint.scale)>100)return false;
  const auto& q=joint.rotation;
  const auto pivot=joints[i].bind_position;
  frame.pose.skinning[i]={pivot,rt::ik_sub(joint.position,pivot),{q.x,q.y,q.z,q.w},joint.scale};
 }
 return true;
}
}
