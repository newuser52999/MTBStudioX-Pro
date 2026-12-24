#include "glb_mesh.hpp"
#include <QFile>
#include <QBuffer>
#include <QImageReader>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QObject>
#include <QQuaternion>
#include <algorithm>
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

 // Decode only referenced BIN images. Never resolve filesystem or network URIs.
 QHash<int,unsigned> decoded;
 qint64 remaining=64*1024*1024;
 unsigned texture(const QJsonObject& info){
  const int i=info.value("index").toInt(-1);
  if(i<0||info.value("texCoord").toInt(0)!=0)return 0;
  const auto source=gltf.value("textures").toArray().at(i).toObject().value("source").toInt(-1);
  if(source<0)return 0;
  if(decoded.contains(source))return decoded.value(source);
  if(decoded.size()>=64)return 0;
  decoded.insert(source,0);
  const auto image=gltf.value("images").toArray().at(source).toObject();
  const auto mime=image.value("mimeType").toString();
  if(image.contains("uri")||(mime!="image/png"&&mime!="image/jpeg"))return 0;
  const auto view=views.at(image.value("bufferView").toInt(-1)).toObject();
  const int start=view.value("byteOffset").toInt(0),length=view.value("byteLength").toInt(-1);
  if(view.value("buffer").toInt(-1)!=0||start<0||length<1||start>bin.size()-length)return 0;
  auto bytes=QByteArray::fromRawData(bin.constData()+start,length);
  QBuffer stream(&bytes);
  if(!stream.open(QIODevice::ReadOnly))return 0;
  QImageReader reader(&stream,mime=="image/png"?"png":"jpeg");
  reader.setAutoDetectImageFormat(false);
  const QSize size=reader.size();
  if(size.isEmpty()||size.width()>8192||size.height()>8192)return 0;
  const qint64 cost=qint64(size.width())*size.height()*4;
  if(cost>remaining)return 0;
  remaining-=cost;
  const auto rgba=reader.read().convertToFormat(QImage::Format_RGBA8888);
  if(rgba.isNull()||rgba.size()!=size)return 0;
  model::Texture texture{unsigned(size.width()),unsigned(size.height()),{}};
  texture.rgba.assign(rgba.constBits(),rgba.constBits()+cost);
  out.textures.push_back(std::move(texture));
  return decoded[source]=unsigned(out.textures.size());
 }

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
  const int components=type=="VEC3"?3:type=="VEC2"?2:type=="SCALAR"?1:0;
  if(components!=want_components)return nullptr;
  int size=0;
  switch(component_type){case 5126:case 5125:size=4;break;case 5123:size=2;break;case 5121:size=1;break;default:return nullptr;}
  if(float_only&&component_type!=5126)return nullptr;
  const double count_d=a.value("count").toDouble(-1);
  const double view_offset=v.value("byteOffset").toDouble(0),view_length=v.value("byteLength").toDouble(-1);
  const double acc_offset=a.value("byteOffset").toDouble(0),stride_d=v.value("byteStride").toDouble(0);
  if(acc_offset>double(bin.size())||count_d<1||count_d>1e9||view_offset<0||view_length<1||acc_offset<0||stride_d<0||stride_d>252)return nullptr;
  count=std::size_t(count_d);
  const std::size_t element=std::size_t(size)*std::size_t(components);
  stride=stride_d>0?std::size_t(stride_d):element;
  if(stride<element||std::size_t(acc_offset)%std::size_t(size)!=0)return nullptr;
  // Whole accessor inside the view, whole view inside the BIN chunk.
  const double needed=acc_offset+double(stride)*double(count-1)+double(element);
  if(needed>view_length||view_offset+view_length>double(bin.size()))return nullptr;
  return bin.constData()+std::size_t(view_offset)+std::size_t(acc_offset);
 }

 bool primitive(const QJsonObject& p,const QMatrix4x4& m){
  if(p.value("mode").toInt(4)!=4){++out.skipped_primitives;return true;}   // triangles only
  int type=0;std::size_t count=0,stride=0;
  const char* pos=accessor(p.value("attributes").toObject().value("POSITION").toInt(-1),3,true,type,count,stride);
  if(!pos){++out.skipped_primitives;return true;}
  if(out.positions.size()+count>std::size_t(std::numeric_limits<unsigned>::max()))return fail(error,QObject::tr("The model has too many vertices."));
  const auto base=unsigned(out.positions.size());
  for(std::size_t i=0;i<count;++i){
   float xyz[3];std::memcpy(xyz,pos+i*stride,12);
   if(!std::isfinite(xyz[0])||!std::isfinite(xyz[1])||!std::isfinite(xyz[2]))return fail(error,QObject::tr("The model has invalid vertex positions."));
   out.positions.push_back(m.map(QVector3D(xyz[0],xyz[1],xyz[2])));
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
  if(out.indices.size()>first){
   const int normalIndex=p.value("attributes").toObject().value("NORMAL").toInt(-1);
   std::size_t normalCount=0,normalStride=0;
   int normalType=0;
   const auto* normals=accessor(normalIndex,3,true,normalType,normalCount,normalStride);
   if(normals&&normalCount==count){
    // The inverse transpose preserves perpendicularity under non-uniform scale.
    bool invertible=false;
    const auto transform=m.inverted(&invertible).transposed();
    if(invertible){
     out.normals.resize(out.positions.size());
     for(std::size_t j=0;j<count;++j){
      float xyz[3];std::memcpy(xyz,normals+j*normalStride,sizeof xyz);
      const auto n=transform.mapVector({xyz[0],xyz[1],xyz[2]});
      if(std::isfinite(n.lengthSquared())&&n.lengthSquared()>1.e-16f)
       out.normals[base+j]=n.normalized();
     }
    }
   }
   const int uvIndex=p.value("attributes").toObject().value("TEXCOORD_0").toInt(-1);
   int kind=0;std::size_t uvCount=0,uvStride=0;
   const auto* coordinates=accessor(uvIndex,2,false,kind,uvCount,uvStride);
   bool valid=coordinates&&uvCount==count&&(kind==5126||
      ((kind==5121||kind==5123)&&accessors.at(uvIndex).toObject().value("normalized").toBool()));
   if(valid){
    out.uv.resize(out.positions.size());
    for(std::size_t j=0;j<count;++j){
     const auto* src=coordinates+j*uvStride;
     float pair[2];
     if(kind==5126)std::memcpy(pair,src,sizeof pair);
     else if(kind==5123){
      std::uint16_t n[2];std::memcpy(n,src,sizeof n);
      pair[0]=n[0]/65535.f;pair[1]=n[1]/65535.f;
     }else{pair[0]=std::uint8_t(src[0])/255.f;pair[1]=std::uint8_t(src[1])/255.f;}
     if(!std::isfinite(pair[0])||!std::isfinite(pair[1])){valid=false;break;}
     out.uv[base+j]={pair[0],pair[1]};
    }
   }
   model::Surface surface;
   const int index=p.value("material").toInt(-1);
   const auto materials=gltf.value("materials").toArray();
   if(index>=0&&index<materials.size()&&materials.at(index).isObject()){
    const auto pbr=materials.at(index).toObject().value("pbrMetallicRoughness").toObject();
    const auto rgb=pbr.value("baseColorFactor").toArray();
    const auto factor=[](const QJsonValue& v){return float(std::clamp(v.toDouble(1),0.,1.));};
    surface={factor(rgb.at(0)),factor(rgb.at(1)),factor(rgb.at(2)),
             factor(pbr.value("metallicFactor")),factor(pbr.value("roughnessFactor"))};
    surface.material=unsigned(index)+1;
    if(!out.materialNames.contains(surface.material)){
     const auto label=materials.at(index).toObject().value("name").toString().left(96).simplified();
     out.materialNames.insert(surface.material,label);
    }
    if(valid){
     const auto normal=materials.at(index).toObject().value("normalTexture").toObject();
     surface.colorMap=texture(pbr.value("baseColorTexture").toObject());
     surface.normalMap=texture(normal);
     const auto occlusion=materials.at(index).toObject().value("occlusionTexture").toObject();
     surface.mrMap=texture(pbr.value("metallicRoughnessTexture").toObject());
     surface.aoMap=texture(occlusion);
     surface.aoStrength=factor(occlusion.value("strength"));
     surface.normalScale=float(std::clamp(normal.value("scale").toDouble(1),-32.,32.));
    }
   }
   out.materials.push_back({out.indices.size(),surface});
  }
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

 bool node(int index,const QMatrix4x4& parent,int depth,int& visited){
  if(index<0||index>=nodes.size()||depth>64||++visited>limits.max_nodes)return fail(error,QObject::tr("The model's node tree is invalid."));
  const auto n=nodes[index].toObject();
  const QMatrix4x4 m=parent*local(n);
  if(n.contains("mesh")){
   const int mi=n.value("mesh").toInt(-1);
   if(mi<0||mi>=meshes.size())return fail(error,QObject::tr("A node points at a missing mesh."));
   ++out.meshes;
   for(const auto p:meshes[mi].toObject().value("primitives").toArray())if(!primitive(p.toObject(),m))return false;
  }
  for(const auto c:n.value("children").toArray())if(!node(c.toInt(-1),m,depth+1,visited))return false;
  return true;
 }

 bool run(){
  accessors=gltf.value("accessors").toArray();views=gltf.value("bufferViews").toArray();
  meshes=gltf.value("meshes").toArray();nodes=gltf.value("nodes").toArray();
  const auto scenes=gltf.value("scenes").toArray();
  int visited=0;
  if(!scenes.isEmpty()){
   const int si=gltf.value("scene").toInt(0);
   if(si<0||si>=scenes.size())return fail(error,QObject::tr("The model's default scene is missing."));
   for(const auto r:scenes[si].toObject().value("nodes").toArray())if(!node(r.toInt(-1),{},0,visited))return false;
  }else{
   // No scene: draw every mesh once, untransformed.
   for(int i=0;i<meshes.size();++i){++out.meshes;for(const auto p:meshes[i].toObject().value("primitives").toArray())if(!primitive(p.toObject(),{}))return false;}
  }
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
 Reader reader{gltf,bin_copy,limits,out,error};
 if(!reader.run())return false;
 if(out.empty())return fail(error,QObject::tr("The model has no triangle meshes this viewer can show."));
 out.min=out.max=out.positions[out.indices.front()];
 for(const auto i:out.indices){
  const auto& p=out.positions[i];
  if(!std::isfinite(p.x())||!std::isfinite(p.y())||!std::isfinite(p.z()))
   return fail(error,QObject::tr("A node transform produces non-finite coordinates."));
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

QByteArray make_box_glb(float sx,float sy,float sz,const model::Surface* surface,bool textured){
 const float x=sx/2,y=sy/2,z=sz/2;
 const float v[]={-x,-y,-z, x,-y,-z, x,y,-z, -x,y,-z, -x,-y,z, x,-y,z, x,y,z, -x,y,z};
 const std::uint16_t idx[]={0,2,1,0,3,2, 4,5,6,4,6,7, 0,1,5,0,5,4, 3,7,6,3,6,2, 0,4,7,0,7,3, 1,2,6,1,6,5};
 QByteArray bin(reinterpret_cast<const char*>(v),sizeof v);
 bin.append(reinterpret_cast<const char*>(idx),sizeof idx);
 while(bin.size()%4)bin.append('\0');
 QJsonObject primitive{{"attributes",QJsonObject{{"POSITION",0}}},{"indices",1}};
 if(surface)primitive.insert("material",0);
 QJsonObject gltf{
  {"asset",QJsonObject{{"version","2.0"},{"generator","MTBStudioX Editor"}}},
  {"scene",0},{"scenes",QJsonArray{QJsonObject{{"nodes",QJsonArray{0}}}}},
  {"nodes",QJsonArray{QJsonObject{{"mesh",0}}}},
  {"meshes",QJsonArray{QJsonObject{{"primitives",QJsonArray{primitive}}}}},
  {"buffers",QJsonArray{QJsonObject{{"byteLength",bin.size()}}}},
  {"bufferViews",QJsonArray{QJsonObject{{"buffer",0},{"byteOffset",0},{"byteLength",int(sizeof v)}},
                            QJsonObject{{"buffer",0},{"byteOffset",int(sizeof v)},{"byteLength",int(sizeof idx)}}}},
  {"accessors",QJsonArray{QJsonObject{{"bufferView",0},{"componentType",5126},{"count",8},{"type","VEC3"},
                                       {"min",QJsonArray{-x,-y,-z}},{"max",QJsonArray{x,y,z}}},
                          QJsonObject{{"bufferView",1},{"componentType",5123},{"count",36},{"type","SCALAR"}}}}};
 if(surface){
  const QJsonObject pbr{{"baseColorFactor",QJsonArray{surface->r,surface->g,surface->b,1}},
                        {"metallicFactor",surface->metal},{"roughnessFactor",surface->roughness}};
  gltf.insert("materials",QJsonArray{QJsonObject{{"pbrMetallicRoughness",pbr}}});
 }
 if(textured&&surface){
  // Synthetic embedded maps for editor regression tests. Reuse the box positions.
  auto views=gltf.value("bufferViews").toArray();
  auto append=[&](const QByteArray& bytes){
   views.append(QJsonObject{{"buffer",0},{"byteOffset",bin.size()},{"byteLength",bytes.size()}});
   bin.append(bytes);while(bin.size()%4)bin.append('\0');
  };
  const float uv[]={0,1,1,1,1,0,0,0, 1,1,2,1,2,0,1,0};
  append(QByteArray(reinterpret_cast<const char*>(uv),sizeof uv));
  auto accessors=gltf.value("accessors").toArray();
  accessors.append(QJsonObject{{"bufferView",2},{"componentType",5126},{"count",8},{"type","VEC2"}});
  gltf["accessors"]=accessors;
  QImage color(128,128,QImage::Format_RGB32),normal(128,128,QImage::Format_RGB32);
  for(int row=0;row<128;++row)for(int col=0;col<128;++col){
   const int x=col%32-16,y=row%32-16;
   const int r=x*x+y*y;
   color.setPixel(col,row,r<126?qRgb(246,192,98):qRgb(36,116,154));
   normal.setPixel(col,row,r<144?qRgb(128+8*x,128+8*y,224):qRgb(128,128,255));
  }
  QImage orm(128,128,QImage::Format_RGB32);
  for(int row=0;row<128;++row)for(int col=0;col<128;++col){
   const int x=col%32-16,y=row%32-16;
   const int r=x*x+y*y;
   orm.setPixel(col,row,qRgb(r>120&&r<175?74:255,r<126?94:255,r<126?255:0));
  }
  for(const auto* img:{&color,&normal,&orm}){
   QByteArray bytes;QBuffer stream(&bytes);stream.open(QIODevice::WriteOnly);
   if(!img->save(&stream,"PNG"))return {};
   append(bytes);
  }
  gltf["buffers"]=QJsonArray{QJsonObject{{"byteLength",bin.size()}}};
  gltf["bufferViews"]=views;
  gltf["images"]=QJsonArray{QJsonObject{{"bufferView",3},{"mimeType","image/png"}},
                            QJsonObject{{"bufferView",4},{"mimeType","image/png"}},
                            QJsonObject{{"bufferView",5},{"mimeType","image/png"}}};
  gltf["textures"]=QJsonArray{QJsonObject{{"source",0}},QJsonObject{{"source",1}},QJsonObject{{"source",2}}};
  primitive["attributes"]=QJsonObject{{"POSITION",0},{"TEXCOORD_0",2}};
  gltf["meshes"]=QJsonArray{QJsonObject{{"primitives",QJsonArray{primitive}}}};
  auto mat=gltf.value("materials").toArray().at(0).toObject();
  auto pbr=mat.value("pbrMetallicRoughness").toObject();
  pbr["baseColorTexture"]=QJsonObject{{"index",0}};
  pbr["metallicRoughnessTexture"]=QJsonObject{{"index",2}};
  mat["occlusionTexture"]=QJsonObject{{"index",2},{"strength",.75}};
  mat["pbrMetallicRoughness"]=pbr;
  mat["normalTexture"]=QJsonObject{{"index",1},{"scale",.85}};
  gltf["materials"]=QJsonArray{mat};
 }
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
