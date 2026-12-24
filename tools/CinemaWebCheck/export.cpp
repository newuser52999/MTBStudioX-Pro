// Bake the native regression fixture, including the camera and bone transforms.
// Binary format v2 consists of little-endian uint32 counts and float32 arrays.
#include "cinema_scene.hpp"
#include <QDataStream>
#include <QSaveFile>
#include <QResource>
#include <random>

using namespace mtb::editor::cinema;

int main(int argc,char** argv){
 const bool stage=(argc==3||argc==4)&&QByteArray(argv[2])=="--stage";
 if(stage&&argc==4&&!QResource::registerResource(QString::fromLocal8Bit(argv[3])))return 4;
 if(argc!=2&&!stage)return 1;
 QSaveFile file(QString::fromLocal8Bit(argv[1]));
 if(!file.open(QIODevice::WriteOnly))return 2;
 QDataStream stream(&file);
 stream.setByteOrder(QDataStream::LittleEndian);
 stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
 mtb::character::CharacterModel actor;
 actor.set_name(L"Ember");
 actor.set_body(mtb::character::Body::Height,1.85);
 auto recipe=Recipe::from(actor,{});
 recipe.portrait=stage&&argc==4;
 Scene scene;
 auto vector=[&](QVector3D v){stream<<v.x()<<v.y()<<v.z();};
 auto matrix=[&](const QMatrix4x4& m){
  for(int k=0;k<16;++k)stream<<m.constData()[k];
 };
 for(bool shortClip:{false,true}){
  recipe.gait=shortClip?2:3;
  recipe.shots=shortClip?"wide:7,portrait:9,reveal:8":"wide:72,portrait:48,reveal:96";
  if(stage){
   recipe.gait=shortClip?2:0;
   recipe.speed=.70*fps/20; // One complete 20-frame run cycle.
  }
  if(!scene.build(recipe))return 3;
  if(!shortClip){
   stream<<quint32(2)<<quint32(scene.vertices.size())<<quint32(scene.indices.size())<<scene.scale;
   for(auto& v:scene.vertices){
    vector(v.position);vector(v.normal);vector(v.color);
    stream<<v.joint<<v.material<<v.roughness;
   }
   for(auto index:scene.indices)stream<<index;
   std::mt19937 rng(71);
   for(int i=0;i<256*256;++i)stream<<quint8(rng()&255);
  }
  stream<<quint32(scene.recipe.frames);
  for(int i=0;i<scene.recipe.frames;++i){
   const auto& pose=scene.poses[i];
   QVector3D eye;
   auto vp=scene.camera(i,eye);
   if(stage&&!shortClip&&i==0){
    eye={0,1,0};
    vp.setToIdentity();
    vp.perspective(44.f,16.f/9,.025f,100.f);
    vp.lookAt(eye,eye+QVector3D(.72f,.105f,.69f),{0,1,0});
   }else if(stage){
    // Side view follows root travel. Keep the ground on the same scanline.
    const QVector3D focus(0,.96f*scene.scale,pose[0].position.z());
    eye=focus+QVector3D(-5,0,shortClip?1.8f:3.6f)*scene.scale;
    vp.setToIdentity();
    vp.ortho(-scene.scale,scene.scale,-scene.scale,scene.scale,.1f,15.f);
    vp.lookAt(eye,focus,{0,1,0});
   }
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
