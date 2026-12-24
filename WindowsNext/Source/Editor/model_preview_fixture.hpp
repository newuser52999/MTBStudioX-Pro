#pragma once
// Synthetic, local-only assets for the editor self-test.
#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
#include <cstdint>

namespace mtb::editor::fixture {
// One sphere accessor shared by several nodes. Non-uniform scale exercises
// inverse-transpose normals. The flattened sphere forms the contact surface.
inline QByteArray material_study(){
 QByteArray bin;
 auto put=[&](auto x){bin.append(reinterpret_cast<const char*>(&x),sizeof x);};
 constexpr int rows=32,cols=64;
 constexpr double pi=3.141592653589793;
 for(int y=0;y<=rows;++y)for(int x=0;x<cols;++x){
  double a=pi*y/rows,b=2*pi*x/cols;
  put(float(std::sin(a)*std::cos(b)));put(float(std::cos(a)));put(float(std::sin(a)*std::sin(b)));
 }
 const int indexStart=int(bin.size());
 for(int y=0;y<rows;++y)for(int x=0;x<cols;++x){
  int i=y*cols+x,j=y*cols+(x+1)%cols;
  for(int k:{i,j,i+cols,j,j+cols,i+cols})put(std::uint16_t(k));
 }
 QJsonArray nodes,materials,meshes;
 auto add=[&](QJsonArray color,double metal,double rough,QJsonArray position,QJsonArray scale){
  const int i=int(nodes.size());
  nodes.append(QJsonObject{{"mesh",i},{"translation",position},{"scale",scale}});
  QJsonObject pbr{{"baseColorFactor",color},{"metallicFactor",metal},{"roughnessFactor",rough}};
  const char* labels[]={"Gold","Glaze","Clay","Base"};
  materials.append(QJsonObject{{"name",QString::fromLatin1(labels[i])},{"pbrMetallicRoughness",pbr}});
  QJsonObject prim{{"attributes",QJsonObject{{"POSITION",0},{"NORMAL",0}}},{"indices",1},{"material",i}};
  meshes.append(QJsonObject{{"primitives",QJsonArray{prim}}});
 };
 add({.91,.49,.12,1},1,.19,{-1.72,0,-.9},{.90,.90,.90});
 add({.03,.36,.43,1},.2,.29,{0,.26,0},{1,1.16,1});
 add({.76,.34,.2,1},.08,.57,{1.72,0,.9},{.90,.90,.90});
 add({.13,.16,.22,1},.45,.36,{0,-1.04,0},{3.15,.17,2.45});
 QJsonObject gltf{{"asset",QJsonObject{{"version","2.0"}}},{"scene",0},
  {"scenes",QJsonArray{QJsonObject{{"nodes",QJsonArray{0,1,2,3}}}}},
  {"nodes",nodes},{"meshes",meshes},{"materials",materials},
  {"buffers",QJsonArray{QJsonObject{{"byteLength",bin.size()}}}},
  {"bufferViews",QJsonArray{QJsonObject{{"buffer",0},{"byteLength",indexStart}},
     QJsonObject{{"buffer",0},{"byteOffset",indexStart},{"byteLength",bin.size()-indexStart}}}},
  {"accessors",QJsonArray{QJsonObject{{"bufferView",0},{"componentType",5126},{"count",(rows+1)*cols},
                                      {"type","VEC3"},{"min",QJsonArray{-1,-1,-1}},{"max",QJsonArray{1,1,1}}},
      QJsonObject{{"bufferView",1},{"componentType",5123},{"count",6*rows*cols},{"type","SCALAR"}}}}};
 auto json=QJsonDocument(gltf).toJson(QJsonDocument::Compact);
 while(json.size()%4)json.append(' ');
 QByteArray out;
 auto word=[&](std::uint32_t x){out.append(reinterpret_cast<const char*>(&x),4);};
 word(0x46546c67);word(2);word(std::uint32_t(28+json.size()+bin.size()));
 word(std::uint32_t(json.size()));word(0x4e4f534a);out.append(json);
 word(std::uint32_t(bin.size()));word(0x004e4942);out.append(bin);
 return out;
}

inline QByteArray loft(){
 QByteArray data("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 64 +X 128\n");
 for(int y=0;y<64;++y)for(int x=0;x<128;++x){
  const bool window=(x%32>7&&x%32<17&&y>8&&y<32);
  if(window)data.append("\360\320\253\203",4);
  else if(y<32)data.append("\112\203\314\200",4);
  else data.append("\230\127\100\176",4);
 }
 return data;
}
}
