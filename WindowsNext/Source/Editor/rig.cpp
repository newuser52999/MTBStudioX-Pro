#include "rig.hpp"
#include <QJsonObject>
#include <QMatrix4x4>

namespace mtb::editor {
namespace {
QQuaternion q(const characters::Quaternion& r){return QQuaternion(r.w,r.x,r.y,r.z);}
}

Bones humanoid_rig(const character::CharacterModel& m){
 using character::Body;
 const float h=float(m.body(Body::Height));
 const float shoulders=0.10f*h*(0.75f+0.5f*float(m.body(Body::Shoulders)));
 const float hips=0.05f*h*(0.75f+0.5f*float(m.body(Body::Hips)));
 const float arms=0.9f+0.2f*float(m.body(Body::Arms));
 const float legs=0.9f+0.2f*float(m.body(Body::Legs));
 Bones b;
 auto add=[&](const char* name,int parent,float x,float y,float z){
  characters::Bone bone;bone.name=name;bone.parent=parent;bone.translation={x,y,z};b.push_back(bone);
  return int(b.size())-1;
 };
 // Root at the hips; +Y up, +X to the character's left, +Z forward.
 const int root=add("hips",-1,0,0.53f*h,0);
 const int spine=add("spine",root,0,0.10f*h,0);
 const int chest=add("chest",spine,0,0.12f*h,0);
 const int neck=add("neck",chest,0,0.10f*h,0);
 add("head",neck,0,0.06f*h,0);
 for(int side:{1,-1}){
  const bool left=side>0;
  const int shoulder=add(left?"shoulder_l":"shoulder_r",chest,side*shoulders*0.35f,0.08f*h,0);
  const int upper=add(left?"upper_arm_l":"upper_arm_r",shoulder,side*shoulders*0.65f,0,0);
  const int lower=add(left?"lower_arm_l":"lower_arm_r",upper,0,-0.17f*h*arms,0);
  add(left?"hand_l":"hand_r",lower,0,-0.15f*h*arms,0);
 }
 for(int side:{1,-1}){
  const bool left=side>0;
  const int thigh=add(left?"upper_leg_l":"upper_leg_r",root,side*hips,-0.02f*h,0);
  const int shin=add(left?"lower_leg_l":"lower_leg_r",thigh,0,-0.24f*h*legs,0);
  add(left?"foot_l":"foot_r",shin,0,-0.24f*h*legs,0.03f*h);
 }
 return b;
}

std::vector<QVector3D> joint_positions(const Bones& bones){
 std::vector<QMatrix4x4> world(bones.size());
 std::vector<QVector3D> out(bones.size());
 for(std::size_t i=0;i<bones.size();++i){
  const auto& b=bones[i];
  QMatrix4x4 local;
  local.translate(b.translation.x,b.translation.y,b.translation.z);
  local.rotate(q(b.rotation).normalized());
  local.scale(b.scale.x,b.scale.y,b.scale.z);
  world[i]=b.parent>=0&&std::size_t(b.parent)<i?world[std::size_t(b.parent)]*local:local;
  out[i]=world[i].map(QVector3D());
 }
 return out;
}

characters::Quaternion rotation_from_degrees(float x,float y,float z){
 const QQuaternion r=QQuaternion::fromEulerAngles(x,y,z).normalized();
 return {r.x(),r.y(),r.z(),r.scalar()};
}
QVector3D degrees_from_rotation(const characters::Quaternion& r){return q(r).normalized().toEulerAngles();}

QJsonArray rig_to_json(const Bones& bones){
 QJsonArray a;
 for(const auto& b:bones)a.append(QJsonObject{
  {"n",QString::fromStdString(b.name)},{"p",b.parent},
  {"t",QJsonArray{b.translation.x,b.translation.y,b.translation.z}},
  {"r",QJsonArray{b.rotation.x,b.rotation.y,b.rotation.z,b.rotation.w}},
  {"s",QJsonArray{b.scale.x,b.scale.y,b.scale.z}}});
 return a;
}

bool rig_from_json(const QJsonArray& array,Bones& bones){
 Bones out;
 for(const auto& v:array){
  const auto o=v.toObject();
  const auto t=o.value("t").toArray(),r=o.value("r").toArray(),s=o.value("s").toArray();
  if(t.size()!=3||r.size()!=4||s.size()!=3)return false;
  characters::Bone b;b.name=o.value("n").toString().toStdString();b.parent=o.value("p").toInt(-2);
  b.translation={float(t[0].toDouble()),float(t[1].toDouble()),float(t[2].toDouble())};
  b.rotation={float(r[0].toDouble()),float(r[1].toDouble()),float(r[2].toDouble()),float(r[3].toDouble())};
  b.scale={float(s[0].toDouble()),float(s[1].toDouble()),float(s[2].toDouble())};
  out.push_back(std::move(b));
 }
 characters::Skeleton check;   // Core decides whether it is a valid skeleton
 if(!check.assign(out))return false;
 bones=std::move(out);return true;
}
}
