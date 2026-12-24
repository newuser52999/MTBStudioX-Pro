#include "cinema_scene.hpp"
#include "cinema_materials.hpp"
#include "cinema_portrait.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QSysInfo>
#include <algorithm>
#include <limits>

namespace mtb::editor::cinema {
namespace {
using Obj=QJsonObject;
using List=QJsonArray;
List xyz(QVector3D v){return {v.x(),v.y(),v.z()};}

// Build the tangent basis after remapping indices. UV seams already have
// separate vertices. A perpendicular fallback handles degenerate UV islands.
std::vector<float> tangent_basis(const std::vector<float>& pos,const std::vector<float>& norm,
                                 const std::vector<float>& uv,const std::vector<quint32>& ix){
 using V=QVector3D;
 auto vec=[](const auto& a,std::size_t i){return V(a[i*3],a[i*3+1],a[i*3+2]);};
 std::vector<V> t(pos.size()/3),b(t.size());
 for(std::size_t i=0;i<ix.size();i+=3){
  const auto a=ix[i],j=ix[i+1],k=ix[i+2];
  const V e=vec(pos,j)-vec(pos,a),f=vec(pos,k)-vec(pos,a);
  const float u=uv[2*j]-uv[2*a],v=uv[2*j+1]-uv[2*a+1];
  const float x=uv[2*k]-uv[2*a],y=uv[2*k+1]-uv[2*a+1],det=u*y-v*x;
  if(std::abs(det)<1e-12f)continue;
  for(auto id:{a,j,k}){
   t[id]+=(e*y-f*v)/det;
   b[id]+=(f*u-e*x)/det;
  }
 }
 std::vector<float> tangents;
 for(std::size_t i=0;i<t.size();++i){
  const V n=vec(norm,i);
  V dir=t[i]-n*V::dotProduct(n,t[i]);
  if(dir.lengthSquared()<1e-9f)dir=V::crossProduct(n,std::abs(n.y())<.9f?V(0,1,0):V(1,0,0));
  dir.normalize();
  const float w=V::dotProduct(V::crossProduct(n,dir),b[i])<0?-1.f:1.f;
  tangents.insert(tangents.end(),{dir.x(),dir.y(),dir.z(),w});
 }
 return tangents;
}

struct Binary {
 QByteArray bytes;
 List views,accessors;
 template<class T>
 int add(const std::vector<T>& values,int width,const char* type,int component=5126,
         int target=0,List minimum={},List maximum={}){
  const auto length=qsizetype(values.size()*sizeof(T));
  Obj view{{"buffer",0},{"byteOffset",int(bytes.size())},{"byteLength",int(length)}};
  if(target)view.insert("target",target);
  Obj item{{"bufferView",int(views.size())},{"componentType",component},
           {"count",int(values.size())/width},{"type",type}};
  if(!minimum.isEmpty()){item["min"]=minimum;item["max"]=maximum;}
  bytes.append(reinterpret_cast<const char*>(values.data()),length);
  while(bytes.size()%4)bytes.append(char(0));
  views.append(view);
  accessors.append(item);
  return int(accessors.size())-1;
 }
};
}

QByteArray Scene::glb()const{
 static_assert(QSysInfo::ByteOrder==QSysInfo::LittleEndian);
 if(vertices.empty()||poses.empty())return {};
 Binary bin;
 std::vector<float> inv,times;
 auto append=[](auto& dst,QVector3D v){dst.insert(dst.end(),{v.x(),v.y(),v.z()});};
 // Each shell has one finish. Compact each primitive independently so
 // importers that copy its attributes never duplicate the entire suit.
 if(indices.empty()||indices.size()%3)return {};
 std::array<std::vector<quint32>,surfaces.size()> batches;
 for(std::size_t i=0;i<indices.size();i+=3){
  const auto a=indices[i],b=indices[i+1],c=indices[i+2];
  if(a>=vertices.size()||b>=vertices.size()||c>=vertices.size())return {};
  const float id=vertices[a].material;
  if(!(id>=0&&id<float(surfaces.size()))||id!=float(unsigned(id))||
     id!=vertices[b].material||id!=vertices[c].material)return {};
  batches[unsigned(id)].insert(batches[unsigned(id)].end(),{a,b,c});
 }
 List materials,primitives,images,textures;
 constexpr auto unused=std::numeric_limits<quint32>::max();
 std::vector<quint32> local(vertices.size(),unused);
 for(std::size_t i=0;i<surfaces.size();++i){
  auto& batch=batches[i];
  if(batch.empty())continue;
  const auto& surface=surfaces[i];
  std::vector<float> position,normal,color,weights,deltas;
  QVector3D lowDelta,highDelta;
  std::vector<quint16> ids;
  QVector3D lo=vertices[batch.front()].position,hi=lo;
  Obj material{{"name",QString::fromLatin1(surface.name)},
               {"pbrMetallicRoughness",Obj{{"metallicFactor",surface.metal},{"roughnessFactor",surface.roughness}}}};
  if(i==std::size_t(Finish::Lamp))material["emissiveFactor"]=xyz(vertices[batch.front()].color);
  if(i==std::size_t(Finish::Hair))material["doubleSided"]=true;
  const bool skinSurface=i==std::size_t(Finish::Skin);
  if(skinSurface){
   for(auto path:{":/editor/skin.jpg",":/editor/skin-normal.jpg"}){
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return {};
    const auto bytes=file.readAll();
    textures.append(Obj{{"source",int(images.size())}});
    images.append(Obj{{"bufferView",int(bin.views.size())},{"mimeType","image/jpeg"}});
    bin.views.append(Obj{{"buffer",0},{"byteOffset",int(bin.bytes.size())},{"byteLength",int(bytes.size())}});
    bin.bytes+=bytes;
    while(bin.bytes.size()%4)bin.bytes.append(char(0));
   }
   auto pbr=material["pbrMetallicRoughness"].toObject();
   pbr["baseColorTexture"]=Obj{{"index",0}};
   pbr["baseColorFactor"]=List{.72,.62,.54,1};
   material["pbrMetallicRoughness"]=pbr;
   material["normalTexture"]=Obj{{"index",1},{"scale",.61}};
  }
  for(auto& index:batch){
   if(local[index]==unused){
    const auto& v=vertices[index];
    local[index]=quint32(position.size()/3);
    for(int k=0;k<3;++k){lo[k]=std::min(lo[k],v.position[k]);hi[k]=std::max(hi[k],v.position[k]);}
    append(position,v.position);append(normal,v.normal);
    if(skinSurface){
     color.insert(color.end(),{v.color.x(),v.color.y()});
     if(index<skinStart||index-skinStart>=blinkOffsets.size())return {};
     const auto delta=blinkOffsets[index-skinStart];
     append(deltas,delta);
     for(int k=0;k<3;++k){
      lowDelta[k]=std::min(lowDelta[k],delta[k]);highDelta[k]=std::max(highDelta[k],delta[k]);
     }
    }
    else append(color,v.color);
    ids.insert(ids.end(),{quint16(v.joint),quint16(v.secondary),0,0});
    weights.insert(weights.end(),{1-v.blend,v.blend,0,0});
   }
   index=local[index];
  }
  Obj attributes{
   {"POSITION",bin.add(position,3,"VEC3",5126,34962,xyz(lo),xyz(hi))},
   {"NORMAL",bin.add(normal,3,"VEC3",5126,34962)},
   {"JOINTS_0",bin.add(ids,4,"VEC4",5123,34962)},
   {"WEIGHTS_0",bin.add(weights,4,"VEC4",5126,34962)}};
  if(skinSurface){
   attributes["TEXCOORD_0"]=bin.add(color,2,"VEC2",5126,34962);
   attributes["TANGENT"]=bin.add(tangent_basis(position,normal,color,batch),4,"VEC4",5126,34962);
  }else attributes["COLOR_0"]=bin.add(color,3,"VEC3",5126,34962);
  Obj primitive{{"attributes",attributes},{"indices",bin.add(batch,1,"SCALAR",5125,34963)},
                {"material",int(materials.size())}};
  if(!blinkOffsets.empty()){
   // All primitives on a glTF mesh must have the same target count.
   // An accessor without a buffer view represents implicit zero deltas.
   const int target=int(bin.accessors.size());
   if(skinSurface)bin.add(deltas,3,"VEC3",5126,34962,xyz(lowDelta),xyz(highDelta));
   else bin.accessors.append(Obj{{"componentType",5126},{"type","VEC3"},{"count",int(position.size()/3)},
                                 {"min",List{0,0,0}},{"max",List{0,0,0}}});
   primitive["targets"]=List{Obj{{"POSITION",target}}};
  }
  primitives.append(primitive);
  materials.append(material);
 }
 List nodes,joint_ids,samplers,channels;
 for(int f=0;f<=recipe.frames;++f)times.push_back(float(f)/fps);
 const int time=bin.add(times,1,"SCALAR",5126,0,{0},{times.back()});
 for(int j=0;j<int(joints.size());++j){
  const auto& joint=joints[j];
  const int parent=joint.parent;
  const auto offset=joint.bind-(parent<0?QVector3D{}:joints[parent].bind);
  QMatrix4x4 ibm;ibm.translate(-joint.bind);
  inv.insert(inv.end(),ibm.constData(),ibm.constData()+16);
  joint_ids.append(j);
  Obj node{{"name",joint.name},{"translation",xyz(offset)}};
  List children;
  for(int k=j+1;k<int(joints.size());++k)if(joints[k].parent==j)children.append(k);
  if(!children.isEmpty())node["children"]=children;
  nodes.append(node);

  // IK samples are world-space. Recover parent-relative translation and
  // rotation for glTF, including the root's forward travel.
  std::vector<float> translations,rotations;
  QQuaternion previous;
  bool translated=false,rotated=false;
  for(const auto& pose:poses){
   auto local=pose[j];
   if(parent>=0){
    const auto inverse=pose[parent].rotation.conjugated();
    local.position=inverse.rotatedVector(local.position-pose[parent].position);
    local.rotation=(inverse*local.rotation).normalized();
   }
   auto q=local.rotation;
   if(QQuaternion::dotProduct(previous,q)<0)q=-q;
   previous=q;
   append(translations,local.position);
   rotations.insert(rotations.end(),{q.x(),q.y(),q.z(),q.scalar()});
   translated|=(local.position-offset).lengthSquared()>1e-12f;
   rotated|=q.vector().lengthSquared()>1e-12f;
  }
  auto channel=[&](QString path,int output){
   channels.append(Obj{{"sampler",int(samplers.size())},{"target",Obj{{"node",j},{"path",path}}}});
   samplers.append(Obj{{"input",time},{"output",output},{"interpolation","LINEAR"}});
  };
  if(translated)channel("translation",bin.add(translations,3,"VEC3"));
  if(rotated)channel("rotation",bin.add(rotations,4,"VEC4"));
 }
 nodes.append(Obj{{"name",recipe.name},{"mesh",0},{"skin",0}});
 const Obj skin{{"joints",joint_ids},{"skeleton",0},{"inverseBindMatrices",bin.add(inv,16,"MAT4")}};
 if(!blinkOffsets.empty()){
  std::vector<float> weights;
  for(int i=0;i<=recipe.frames;++i)weights.push_back(blink(i));
  channels.append(Obj{{"sampler",int(samplers.size())},
                      {"target",Obj{{"node",int(joints.size())},{"path","weights"}}}});
  samplers.append(Obj{{"input",time},{"output",bin.add(weights,1,"SCALAR")},{"interpolation","LINEAR"}});
 }
 const Obj animation{{"name",recipe.name},{"samplers",samplers},{"channels",channels}};
 Obj doc{
  {"asset",Obj{{"version","2.0"},{"generator","MTBStudioX Editor"}}},
  {"buffers",List{Obj{{"byteLength",int(bin.bytes.size())}}}},
  {"bufferViews",bin.views},{"accessors",bin.accessors},{"nodes",nodes},
  {"skins",List{skin}},{"meshes",List{Obj{{"primitives",primitives}}}},
  {"materials",materials},{"animations",List{animation}},
  {"scene",0},{"scenes",List{Obj{{"nodes",List{0,int(joints.size())}}}}}};
 if(!images.isEmpty()){
  doc["images"]=images;doc["textures"]=textures;
  auto asset=doc["asset"].toObject();
  asset["copyright"]=QString::fromUtf8(portraitCredit);
  doc["asset"]=asset;
 }
 auto header=QJsonDocument(doc).toJson(QJsonDocument::Compact);
 while(header.size()%4)header.append(' ');
 QByteArray out("glTF");
 auto word=[&](quint32 n){out.append(reinterpret_cast<const char*>(&n),4);};
 word(2);word(quint32(28+header.size()+bin.bytes.size()));
 word(quint32(header.size()));out.append("JSON");out.append(header);
 word(quint32(bin.bytes.size()));out.append("BIN\0",4);out.append(bin.bytes);
 return out;
}
}
