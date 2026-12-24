// Bake the native regression fixture, including the camera and bone transforms.
// Binary format v1 consists of little-endian uint32 counts and float32 arrays.
#include "cinema_scene.hpp"
#include <QDataStream>
#include <QSaveFile>
#include <random>

using namespace mtb::editor::cinema;

int main(int argc,char** argv){
 if(argc!=2)return 1;
 QSaveFile file(QString::fromLocal8Bit(argv[1]));
 if(!file.open(QIODevice::WriteOnly))return 2;
 QDataStream stream(&file);
 stream.setByteOrder(QDataStream::LittleEndian);
 stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
 mtb::character::CharacterModel actor;
 actor.set_name(L"Ember");
 actor.set_body(mtb::character::Body::Height,1.85);
 auto recipe=Recipe::from(actor,{});
 Scene scene;
 auto vector=[&](QVector3D v){stream<<v.x()<<v.y()<<v.z();};
 auto matrix=[&](const QMatrix4x4& m){
  for(int k=0;k<16;++k)stream<<m.constData()[k];
 };
 for(bool shortClip:{false,true}){
  recipe.gait=shortClip?2:3;
  recipe.shots=shortClip?"wide:7,portrait:9,reveal:8":"wide:72,portrait:48,reveal:96";
  if(!scene.build(recipe))return 3;
  if(!shortClip){
   stream<<quint32(1)<<quint32(scene.vertices.size())<<quint32(scene.indices.size())<<scene.scale;
   for(auto& v:scene.vertices){
    vector(v.position);vector(v.normal);vector(v.color);
    stream<<v.joint<<v.glass<<v.light;
   }
   for(auto index:scene.indices)stream<<index;
   std::mt19937 rng(71);
   for(int i=0;i<256*256;++i)stream<<quint8(rng()&255);
  }
  stream<<quint32(scene.recipe.frames);
  for(int i=0;i<scene.recipe.frames;++i){
   const auto& pose=scene.poses[i];
   QVector3D eye;
   const auto vp=scene.camera(i,eye);
   vector(eye);stream<<pose[0].position.z();
   matrix(vp);matrix(vp.inverted());
   for(size_t j=0;j<pose.size();++j){
    QMatrix4x4 bone;
    bone.translate(pose[j].position);
    bone.rotate(pose[j].rotation);
    bone.translate(-scene.joints[j].bind);
    matrix(bone);
   }
  }
 }
 return stream.status()==QDataStream::Ok&&file.commit()?0:4;
}
