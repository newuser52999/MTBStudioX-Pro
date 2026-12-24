#include "glb_mesh.hpp"
#include <QFile>
#include <QSet>
#include <algorithm>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QObject>
#include <QQuaternion>
#include <cmath>
#include <cstring>
#include <limits>

namespace mtb::editor {
namespace {
std::uint32_t u32(const char* p){std::uint32_t v;std::memcpy(&v,p,4);return v;}   // GLB is little-endian; Windows x64 is too
bool fail(QString* e,const QString& text){if(e)*e=text;return false;}

struct Reader {
 const QJsonObject& gltf;const QByteArray& bin;const GlbLimits& limits;GlbMesh& out;QString* error;
 QJsonArray accessors,views,meshes,nodes;
 std::vector<QMatrix4x4> world;
 std::vector<bool> active;
 std::vector<int> order;

 // Returns a pointer and element stride for an accessor, or nullptr.
 const char* accessor(int index,int want_components,bool float_only,int& component_type,std::size_t& count,std::size_t& stride){
  if(index<0||index>=accessors.size())return nullptr;
  const auto a=accessors[index].toObject();
  if(a.contains("sparse"))return nullptr;
  const int view_index=a.value("bufferView").toInt(-1);
  if(view_index<0||view_index>=views.size())return nullptr;
  const auto v=views[view_index].toObject();
  if(v.value("buffer").toInt(0)!=0)return nullptr;
  component_type=a.value("componentType").toInt();
  const QString type=a.value("type").toString();
  const int components=type=="MAT4"?16:type=="VEC4"?4:type=="VEC3"?3:type=="SCALAR"?1:0;
  if(components!=want_components)return nullptr;
  int size=0;
  switch(component_type){case 5126:case 5125:size=4;break;case 5123:size=2;break;case 5121:size=1;break;default:return nullptr;}
  if(float_only&&component_type!=5126)return nullptr;
  const double count_d=a.value("count").toDouble(-1);
  const double view_offset=v.value("byteOffset").toDouble(0),view_length=v.value("byteLength").toDouble(-1);
  const double acc_offset=a.value("byteOffset").toDouble(0),stride_d=v.value("byteStride").toDouble(0);
  if(count_d<1||count_d>1e9||view_offset<0||view_length<1||acc_offset<0||stride_d<0||stride_d>252)return nullptr;
  if(acc_offset>double(bin.size())||std::trunc(count_d)!=count_d||
     std::trunc(view_offset)!=view_offset||std::trunc(view_length)!=view_length||
     std::trunc(acc_offset)!=acc_offset||std::trunc(stride_d)!=stride_d)return nullptr;
  count=std::size_t(count_d);
  const std::size_t element=std::size_t(size)*std::size_t(components);
  stride=stride_d>0?std::size_t(stride_d):element;
  if(stride<element||std::size_t(acc_offset)%std::size_t(size)!=0)return nullptr;
  // Whole accessor inside the view, whole view inside the BIN chunk.
  const double needed=acc_offset+double(stride)*double(count-1)+double(element);
  if(needed>view_length||view_offset+view_length>double(bin.size()))return nullptr;
  return bin.constData()+std::size_t(view_offset)+std::size_t(acc_offset);
 }

 struct Joint {
  std::uint16_t node;
  QMatrix4x4 bind;
 };
 using Palette=std::vector<Joint>;
 bool palette(int index,Palette& result){
  const auto skins=gltf.value("skins").toArray();
  if(index<0||index>=skins.size())return false;
  const auto skin=skins[index].toObject();
  const auto list=skin.value("joints").toArray();
  if(list.isEmpty()||list.size()>1024)return false;
  const char* data=nullptr;
  int type=0;
  std::size_t count=0,stride=0;
  if(skin.contains("inverseBindMatrices")){
   data=accessor(skin.value("inverseBindMatrices").toInt(-1),16,true,type,count,stride);
   if(!data||count<std::size_t(list.size()))return false;
  }
  QSet<int> seen;
  for(const auto value:list){
   const int id=value.toInt(-1);
   if(id<0||id>=nodes.size()||!active[std::size_t(id)]||seen.contains(id))return false;
   seen.insert(id);
   QMatrix4x4 inverse;
   if(data){
    float matrix[16];
    std::memcpy(matrix,data+result.size()*stride,sizeof matrix);
    for(float x:matrix)if(!std::isfinite(x))return false;
    inverse=QMatrix4x4(matrix).transposed();
    if(!inverse.isAffine()||inverse.determinant()==0)return false;
   }
   result.push_back({std::uint16_t(id),world[std::size_t(id)]*inverse});
  }
  return true;
 }

 struct Attribute {
  const char* bytes=nullptr;
  int type=0;
  std::size_t stride=0;
  bool read(Reader& r,int id,std::size_t count,bool weights){
   std::size_t n=0;
   bytes=r.accessor(id,4,false,type,n,stride);
   if(!bytes||n!=count)return false;
   const bool norm=r.accessors[id].toObject().value("normalized").toBool();
   if(type==5126)return weights&&!norm;
   return (type==5121||type==5123)&&norm==weights;
  }
  float value(std::size_t i,std::size_t slot)const{
   const char* row=bytes+i*stride;
   if(type==5126){float f;std::memcpy(&f,row+4*slot,4);return f;}
   if(type==5123){std::uint16_t u;std::memcpy(&u,row+2*slot,2);return float(u);}
   return float(std::uint8_t(row[slot]));
  }
 };

 bool bind(const QJsonObject& attributes,const Palette& joints,std::size_t base,std::size_t count){
  if(joints.empty())return !attributes.contains("JOINTS_0")&&!attributes.contains("WEIGHTS_0");
  Attribute ids,weights;
  if(attributes.contains("JOINTS_1")||attributes.contains("WEIGHTS_1")||
     !ids.read(*this,attributes.value("JOINTS_0").toInt(-1),count,false)||
     !weights.read(*this,attributes.value("WEIGHTS_0").toInt(-1),count,true))return false;
  out.skin.resize(base+count);
  for(std::size_t i=0;i<count;++i){
   auto& vertex=out.skin[base+i];
   float sum=0;
   for(std::size_t k=0;k<4;++k){
    const auto j=std::size_t(ids.value(i,k));
    const float w=weights.value(i,k);
    if(j>=joints.size()||!std::isfinite(w)||w<0||(weights.type==5126&&w>1))return false;
    vertex.nodes[k]=joints[j].node;
    vertex.weights[k]=w;
    sum+=w;
   }
   if(sum<=1.e-8f)return false;
   // Skinned POSITION is mesh-local. glTF replaces the mesh node transform
   // with jointWorld * inverseBindMatrix, including unit and axis conversion.
   QVector3D point;
   for(std::size_t k=0;k<4;++k){
    vertex.weights[k]/=sum;
    if(vertex.weights[k]==0)continue;
    const auto j=std::size_t(ids.value(i,k));
    point+=joints[j].bind.map(out.positions[base+i])*vertex.weights[k];
   }
   if(!valid(point))return false;
   out.positions[base+i]=point;
  }
  return true;
 }

 static bool valid(QVector3D p){
  return std::isfinite(p.x())&&std::isfinite(p.y())&&std::isfinite(p.z());
 }
 unsigned color(const QJsonObject& primitive)const{
  const auto materials=gltf.value("materials").toArray();
  const int i=primitive.value("material").toInt(-1);
  if(i<0||i>=materials.size())return 0x789cf4;
  const auto factor=materials[i].toObject().value("pbrMetallicRoughness").toObject().value("baseColorFactor").toArray();
  if(factor.size()!=4)return 0x789cf4;
  unsigned rgb=0;
  for(int k=0;k<3;++k)rgb=(rgb<<8)|unsigned(255*std::pow(std::clamp(factor[k].toDouble(),0.,1.),1./2.2));
  return rgb;
 }

 bool primitive(const QJsonObject& p,const QMatrix4x4& m,const Palette& joints){
  if(p.value("mode").toInt(4)!=4){++out.skipped_primitives;return true;}   // triangles only
  int type=0;std::size_t count=0,stride=0;
  const char* pos=accessor(p.value("attributes").toObject().value("POSITION").toInt(-1),3,true,type,count,stride);
  if(!pos){++out.skipped_primitives;return true;}
  if(out.positions.size()+count>limits.max_vertices)return fail(error,QObject::tr("The model has too many vertices."));
  const auto base=unsigned(out.positions.size());
  for(std::size_t i=0;i<count;++i){
   float xyz[3];std::memcpy(xyz,pos+i*stride,12);
   if(!std::isfinite(xyz[0])||!std::isfinite(xyz[1])||!std::isfinite(xyz[2]))return fail(error,QObject::tr("The model has invalid vertex positions."));
   QVector3D point(xyz[0],xyz[1],xyz[2]);
   if(joints.empty())point=m.map(point);
   if(!valid(point))return fail(error,QObject::tr("Invalid node transformation."));
   out.positions.push_back(point);
  }
  std::size_t first=out.indices.size();
  if(p.contains("indices")){
   std::size_t icount=0,istride=0;
   const char* idx=accessor(p.value("indices").toInt(-1),1,false,type,icount,istride);
   if(!idx||type==5126||icount%3){++out.skipped_primitives;out.positions.resize(base);return true;}
   if(out.triangles()+icount/3>limits.max_triangles)return fail(error,QObject::tr("The model has more than %1 triangles.").arg(limits.max_triangles));
   for(std::size_t i=0;i<icount;++i){
    const char* e=idx+i*istride;std::uint32_t v=0;
    if(type==5121)v=std::uint8_t(*e);else if(type==5123){std::uint16_t s;std::memcpy(&s,e,2);v=s;}else std::memcpy(&v,e,4);
    if(v>=count){out.indices.resize(first);out.positions.resize(base);++out.skipped_primitives;return true;}
    out.indices.push_back(base+v);
   }
  }else{
   if(count%3){++out.skipped_primitives;out.positions.resize(base);return true;}
   if(out.triangles()+count/3>limits.max_triangles)return fail(error,QObject::tr("The model has more than %1 triangles.").arg(limits.max_triangles));
   for(std::size_t i=0;i<count;++i)out.indices.push_back(base+unsigned(i));
  }
  if(!bind(p.value("attributes").toObject(),joints,base,count))
   return fail(error,QObject::tr("Invalid skin attributes. Use one set of up to four joint weights per vertex."));
  out.colors.insert(out.colors.end(),(out.indices.size()-first)/3,color(p));
  ++out.primitives;return true;
 }

 static QMatrix4x4 local(const QJsonObject& n){
  QMatrix4x4 m;
  const auto matrix=n.value("matrix").toArray();
  if(matrix.size()==16){
   float v[16];for(int i=0;i<16;++i)v[i]=float(matrix[i].toDouble());
   return QMatrix4x4(v).transposed();   // glTF is column-major
  }
  const auto t=n.value("translation").toArray(),r=n.value("rotation").toArray(),s=n.value("scale").toArray();
  if(t.size()==3)m.translate(float(t[0].toDouble()),float(t[1].toDouble()),float(t[2].toDouble()));
  if(r.size()==4)m.rotate(QQuaternion(float(r[3].toDouble()),float(r[0].toDouble()),float(r[1].toDouble()),float(r[2].toDouble())).normalized());
  if(s.size()==3)m.scale(float(s[0].toDouble()),float(s[1].toDouble()),float(s[2].toDouble()));
  return m;
 }

 // Resolve every scene transform before decoding any palette. Joint nodes
 // can follow the mesh or live below a separate armature root.
 bool node(int index,int parent,int depth){
  if(index<0||index>=nodes.size()||depth>64||active[std::size_t(index)])
   return fail(error,QObject::tr("The model's node tree is invalid."));
  const auto i=std::size_t(index);
  active[i]=true;
  const auto n=nodes[index].toObject();
  world[i]=(parent<0?QMatrix4x4{}:world[std::size_t(parent)])*local(n);
  for(int k=0;k<16;++k)if(!std::isfinite(world[i].constData()[k])||!world[i].isAffine())
   return fail(error,QObject::tr("Invalid node transformation."));
  out.nodes[i]={n.value("name").toString(),world[i].map(QVector3D{}),parent};
  order.push_back(index);
  for(const auto c:n.value("children").toArray())if(!node(c.toInt(-1),index,depth+1))return false;
  return true;
 }

 bool run(){
  accessors=gltf.value("accessors").toArray();views=gltf.value("bufferViews").toArray();
  meshes=gltf.value("meshes").toArray();nodes=gltf.value("nodes").toArray();
  const auto scenes=gltf.value("scenes").toArray();
  if(nodes.size()>limits.max_nodes||nodes.size()>65535)return fail(error,QObject::tr("Too many nodes."));
  const auto count=std::size_t(nodes.size());
  world.resize(count);active.resize(count);out.nodes.resize(count);
  if(!scenes.isEmpty()){
   const int si=gltf.value("scene").toInt(0);
   if(si<0||si>=scenes.size())return fail(error,QObject::tr("The model's default scene is missing."));
   for(const auto r:scenes[si].toObject().value("nodes").toArray())if(!node(r.toInt(-1),-1,0))return false;
  }else if(!nodes.isEmpty()){
   QSet<int> children;
   for(const auto n:nodes)for(const auto c:n.toObject().value("children").toArray())children.insert(c.toInt(-1));
   for(int i=0;i<nodes.size();++i)if(!children.contains(i)&&!node(i,-1,0))return false;
   if(order.size()!=count)return fail(error,QObject::tr("Invalid scene graph."));
  }else{
   for(int i=0;i<meshes.size();++i){
    ++out.meshes;
    for(const auto p:meshes[i].toObject().value("primitives").toArray())if(!primitive(p.toObject(),{},{}))return false;
   }
  }
  for(int index:order){
   const auto n=nodes[index].toObject();
   if(!n.contains("mesh"))continue;
   const int mi=n.value("mesh").toInt(-1);
   if(mi<0||mi>=meshes.size())return fail(error,QObject::tr("A node points at a missing mesh."));
   Palette joints;
   if(n.contains("skin")&&!palette(n.value("skin").toInt(-1),joints))
    return fail(error,QObject::tr("Invalid joint palette or inverse bind matrices."));
   ++out.meshes;
   for(const auto p:meshes[mi].toObject().value("primitives").toArray())
    if(!primitive(p.toObject(),world[std::size_t(index)],joints))return false;
  }
  if(!out.skin.empty())out.skin.resize(out.positions.size());
  return true;
 }
};
}

bool read_glb_mesh(const QByteArray& bytes,GlbMesh& out,QString* error,const GlbLimits& limits){
 out=GlbMesh{};
 if(bytes.size()<20||std::size_t(bytes.size())>limits.max_bytes)return fail(error,QObject::tr("The file is empty or too large."));
 const char* d=bytes.constData();
 if(std::memcmp(d,"glTF",4)!=0||u32(d+4)!=2)return fail(error,QObject::tr("This is not a GLB 2.0 file."));
 if(u32(d+8)!=std::uint32_t(bytes.size()))return fail(error,QObject::tr("The GLB length does not match the file size."));
 QByteArray json,bin;
 for(std::size_t at=12;at+8<=std::size_t(bytes.size());){
  const std::uint32_t length=u32(d+at),type=u32(d+at+4);
  if(length>std::size_t(bytes.size())-at-8)return fail(error,QObject::tr("A GLB chunk runs past the end of the file."));
  if(type==0x4E4F534Au&&json.isNull())json=QByteArray(d+at+8,int(length));
  else if(type==0x004E4942u&&bin.isNull())bin=QByteArray::fromRawData(d+at+8,int(length));
  at+=8+((length+3u)&~3u);
 }
 if(json.isEmpty())return fail(error,QObject::tr("The GLB has no JSON chunk."));
 QJsonParseError parse{};
 const auto doc=QJsonDocument::fromJson(json,&parse);
 if(parse.error!=QJsonParseError::NoError||!doc.isObject())return fail(error,QObject::tr("The GLB JSON is invalid."));
 const QByteArray bin_copy(bin.constData(),bin.size());   // detach from the caller's buffer
 const auto gltf=doc.object();
 Reader reader{gltf,bin_copy,limits,out,error,{},{},{},{},{},{},{}};
 if(!reader.run()){out={};return false;}
 if(out.empty())return fail(error,QObject::tr("The model has no triangle meshes this viewer can show."));
 out.min=out.max=out.positions[out.indices.front()];
 for(const auto i:out.indices){
  const auto& p=out.positions[i];
  out.min=QVector3D(std::min(out.min.x(),p.x()),std::min(out.min.y(),p.y()),std::min(out.min.z(),p.z()));
  out.max=QVector3D(std::max(out.max.x(),p.x()),std::max(out.max.y(),p.y()),std::max(out.max.z(),p.z()));
 }
 return true;
}

bool read_glb_mesh_file(const QString& path,GlbMesh& out,QString* error,const GlbLimits& limits){
 QFile f(path);
 if(!f.open(QIODevice::ReadOnly))return fail(error,QObject::tr("%1 could not be opened.").arg(path));
 if(std::size_t(f.size())>limits.max_bytes)return fail(error,QObject::tr("%1 is larger than %2 MB.").arg(path).arg(limits.max_bytes/(1024*1024)));
 return read_glb_mesh(f.readAll(),out,error,limits);
}

QByteArray make_box_glb(float sx,float sy,float sz){
 const float x=sx/2,y=sy/2,z=sz/2;
 const float v[]={-x,-y,-z, x,-y,-z, x,y,-z, -x,y,-z, -x,-y,z, x,-y,z, x,y,z, -x,y,z};
 const std::uint16_t idx[]={0,2,1,0,3,2, 4,5,6,4,6,7, 0,1,5,0,5,4, 3,7,6,3,6,2, 0,4,7,0,7,3, 1,2,6,1,6,5};
 QByteArray bin(reinterpret_cast<const char*>(v),sizeof v);
 bin.append(reinterpret_cast<const char*>(idx),sizeof idx);
 while(bin.size()%4)bin.append('\0');
 const QJsonObject gltf{
  {"asset",QJsonObject{{"version","2.0"},{"generator","MTBStudioX Editor"}}},
  {"scene",0},{"scenes",QJsonArray{QJsonObject{{"nodes",QJsonArray{0}}}}},
  {"nodes",QJsonArray{QJsonObject{{"mesh",0}}}},
  {"meshes",QJsonArray{QJsonObject{{"primitives",QJsonArray{QJsonObject{{"attributes",QJsonObject{{"POSITION",0}}},{"indices",1}}}}}}},
  {"buffers",QJsonArray{QJsonObject{{"byteLength",bin.size()}}}},
  {"bufferViews",QJsonArray{QJsonObject{{"buffer",0},{"byteOffset",0},{"byteLength",int(sizeof v)}},
                            QJsonObject{{"buffer",0},{"byteOffset",int(sizeof v)},{"byteLength",int(sizeof idx)}}}},
  {"accessors",QJsonArray{QJsonObject{{"bufferView",0},{"componentType",5126},{"count",8},{"type","VEC3"},
                                       {"min",QJsonArray{-x,-y,-z}},{"max",QJsonArray{x,y,z}}},
                          QJsonObject{{"bufferView",1},{"componentType",5123},{"count",36},{"type","SCALAR"}}}}};
 QByteArray json=QJsonDocument(gltf).toJson(QJsonDocument::Compact);
 while(json.size()%4)json.append(' ');
 QByteArray out;
 auto put=[&](std::uint32_t value){out.append(reinterpret_cast<const char*>(&value),4);};
 put(0x46546C67u);put(2);put(std::uint32_t(12+8+json.size()+8+bin.size()));
 put(std::uint32_t(json.size()));put(0x4E4F534Au);out.append(json);
 put(std::uint32_t(bin.size()));put(0x004E4942u);out.append(bin);
 return out;
}
}
