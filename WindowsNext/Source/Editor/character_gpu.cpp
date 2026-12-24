#include "character_gpu.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <QFile>
#include <QGuiApplication>
#include <QOffscreenSurface>
#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace mtb::editor {
namespace {
using Vec=LiveMesh::Vec;
using View=CharacterGpu::View;
using Binding=QRhiShaderResourceBinding;
using Pipeline=QRhiGraphicsPipeline;
template<class T> using Ptr=std::unique_ptr<T>;
struct Vertex {
 QVector3D position,normal;
 std::array<QVector2D,5> uv{};
};
// Matches std140 in the baked shaders. Use plain arrays to avoid Qt padding.
struct SceneData {
 float mvp[16],light[16],eye[4],sun[4],settings[4];
};
struct MaterialData {
 std::array<float,4> base,factors,emission,flags;
};
static_assert(sizeof(SceneData)==176 && sizeof(MaterialData)==64 && sizeof(Vertex)==64);
struct Draw {unsigned part,first,count;};
struct Face {float depth;unsigned part,first;};
struct Target {
 Ptr<QRhiTexture> color;
 Ptr<QRhiRenderBuffer> depth;
 Ptr<QRhiRenderPassDescriptor> pass;
 Ptr<QRhiTextureRenderTarget> target;
 Ptr<QRhiBuffer> scene;
 bool create(QRhi& r,QSize size){
  color.reset(r.newTexture(QRhiTexture::RGBA8,size,1,QRhiTexture::RenderTarget|QRhiTexture::UsedAsTransferSource));
  depth.reset(r.newRenderBuffer(QRhiRenderBuffer::DepthStencil,size));
  scene.reset(r.newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,sizeof(SceneData)));
  if(!color->create()||!depth->create()||!scene->create())return false;
  target.reset(r.newTextureRenderTarget({QRhiColorAttachment(color.get()),depth.get()}));
  pass.reset(target->newCompatibleRenderPassDescriptor());
  target->setRenderPassDescriptor(pass.get());
  return target->create();
 }
};
struct Image {
 Ptr<QRhiTexture> texture;
 Ptr<QRhiSampler> sampler;
 bool create(QRhi& r,const GlbTexture& source){
  auto wrap=[](int mode){return mode==33071?QRhiSampler::ClampToEdge:
                               mode==33648?QRhiSampler::Mirror:QRhiSampler::Repeat;};
  const auto filter=source.nearest?QRhiSampler::Nearest:QRhiSampler::Linear;
  texture.reset(r.newTexture(QRhiTexture::RGBA8,source.image.size()));
  sampler.reset(r.newSampler(filter,filter,QRhiSampler::None,wrap(source.wrap_s),wrap(source.wrap_t)));
  return texture->create()&&sampler->create();
 }
};
struct Material {
 Ptr<QRhiBuffer> data;
 Ptr<QRhiShaderResourceBindings> shadow,lit;
};
QShader load(const QString& name){
 QFile file(":/shaders/"+name+".qsb");
 return file.open(QIODevice::ReadOnly)?QShader::fromSerialized(file.readAll()):QShader{};
}
QVector3D xyz(Vec v){return {float(v.x),float(v.y),float(v.z)};}
constexpr unsigned extraVertices=1024,extraIndices=1536;

struct Resources {
 std::shared_ptr<const GlbMesh> mesh;
 Target shadow,lit;
 Ptr<QRhiBuffer> vertices,indices;
 Ptr<QRhiSampler> point;
 std::vector<Image> images;
 std::vector<Material> materials;
 Ptr<Pipeline> caster,solid,blend;
 std::vector<Vertex> verts;
 std::vector<unsigned> order;
 std::vector<Face> faces;
 std::vector<Draw> draws;
 unsigned opaque=0;
 bool uploaded=false;
 bool create(QRhi& r,QSize size);
 void prepare(const CharacterSession&,const std::vector<Vec>&,const View&);
 void upload(QRhiResourceUpdateBatch&,QRhi&,const View&,float scale);
 void draw(QRhiCommandBuffer&,Target&,Pipeline&,unsigned first,unsigned end)const;
};

bool Resources::create(QRhi& r,QSize size){
 const int side=size.height()<160?256:1024;
 if(!shadow.create(r,{side,side})||!lit.create(r,size))return false;
 vertices.reset(r.newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::VertexBuffer,
                            quint32((mesh->positions.size()+extraVertices)*sizeof(Vertex))));
 indices.reset(r.newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::IndexBuffer,
                           quint32((mesh->indices.size()+extraIndices)*sizeof(unsigned))));
 point.reset(r.newSampler(QRhiSampler::Nearest,QRhiSampler::Nearest,QRhiSampler::None,
                          QRhiSampler::ClampToEdge,QRhiSampler::ClampToEdge));
 if(!vertices->create()||!indices->create()||!point->create())return false;

 // Index zero supplies neutral values for unused channels.
 images.resize(mesh->textures.size()+1);
 if(!images.front().create(r,{QImage(1,1,QImage::Format_RGBA8888)}))return false;
 for(std::size_t i=0;i<mesh->textures.size();++i)
  if(!images[i+1].create(r,mesh->textures[i]))return false;
 materials.resize(mesh->parts.size()+1);
 for(std::size_t i=0;i<materials.size();++i){
  auto& m=materials[i];
  const GlbPart& part=i<mesh->parts.size()?mesh->parts[i]:GlbPart{};
  // D3D11 requires dynamic uniform buffers, even for constant material data.
  m.data.reset(r.newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,sizeof(MaterialData)));
  if(!m.data->create())return false;
  auto map=[&](int binding){
   const auto& image=images[std::size_t(1+part.maps[std::size_t(binding-2)])];
   return Binding::sampledTexture(binding,Binding::FragmentStage,image.texture.get(),image.sampler.get());
  };
  const auto data=Binding::uniformBuffer(1,Binding::FragmentStage,m.data.get());
  m.shadow.reset(r.newShaderResourceBindings());
  m.shadow->setBindings({Binding::uniformBuffer(0,Binding::VertexStage,shadow.scene.get()),data,map(2)});
  m.lit.reset(r.newShaderResourceBindings());
  m.lit->setBindings({Binding::uniformBuffer(0,Binding::VertexStage|Binding::FragmentStage,lit.scene.get()),
    data,map(2),map(3),map(4),map(5),map(6),Binding::sampledTexture(7,Binding::FragmentStage,shadow.color.get(),point.get())});
  if(!m.shadow->create()||!m.lit->create())return false;
 }
 const auto vertex=load("character.vert"),fragment=load("character.frag"),depth=load("shadow.frag");
 if(!vertex.isValid()||!fragment.isValid()||!depth.isValid())return false;
 using Attr=QRhiVertexInputAttribute;
 QRhiVertexInputLayout layout;
 layout.setBindings({QRhiVertexInputBinding(sizeof(Vertex))});
 layout.setAttributes({{0,0,Attr::Float3,0},{0,1,Attr::Float3,12},{0,2,Attr::Float2,24},{0,3,Attr::Float2,32},
                       {0,4,Attr::Float2,40},{0,5,Attr::Float2,48},{0,6,Attr::Float2,56}});
 const auto pipeline=[&](Ptr<Pipeline>& p,bool light,bool transparent){
  p.reset(r.newGraphicsPipeline());
  p->setShaderStages({{QRhiShaderStage::Vertex,vertex},{QRhiShaderStage::Fragment,light?depth:fragment}});
  p->setVertexInputLayout(layout);
  p->setDepthTest(true);p->setDepthWrite(!transparent);
  p->setDepthOp(Pipeline::LessOrEqual);
  Pipeline::TargetBlend mode;
  mode.enable=transparent;
  p->setTargetBlends({mode});
  p->setRenderPassDescriptor((light?shadow:lit).pass.get());
  p->setShaderResourceBindings((light?materials.front().shadow:materials.front().lit).get());
  return p->create();
 };
 return pipeline(caster,true,false)&&pipeline(solid,false,false)&&pipeline(blend,false,true);
}

void Resources::prepare(const CharacterSession& session,const std::vector<Vec>& points,const View& view){
 namespace rt=mtbx::character;
 // Recenter before narrowing to floats. The shadow frustum, bias and camera
 // depth range stay in character-relative units at every supported height.
 const auto local=[&](Vec p){return xyz(rt::ik_sub(p,view.target))/float(session.scale());};
 verts.clear();order.clear();faces.clear();draws.clear();
 verts.resize(points.size());
 for(std::size_t i=0;i<points.size();++i){
  auto& v=verts[i];
  v.position=local(points[i]);
  if(i<mesh->uv.size())v.uv[0]=mesh->uv[i];
  for(std::size_t j=0;j<mesh->extra_uv.size();++j)
   if(i<mesh->extra_uv[j].size())v.uv[j+1]=mesh->extra_uv[j][i];
 }
 // Shadow receivers follow the actual collision surfaces. Transparent black
 // leaves the underlying editor grid intact outside the character's shadow.
 const auto quad=[&](Vec a,Vec b,Vec c,Vec d){
  const auto i=unsigned(verts.size());
  for(Vec p:{a,b,c,d})verts.push_back({local(p),{0,1,0}});
  order.insert(order.end(),{i,i+1,i+2,i,i+2,i+3});
 };
 for(const auto& box:session.solids())if(box.id<6){
  auto corner=[&](double x,double z){
   const auto h=box.half_extent;
   return rt::ik_add_scaled(box.center,rt::rotate(box.rotation,{h.x*x,h.y,h.z*z}),1);
  };
  quad(corner(-1,-1),corner(1,-1),corner(1,1),corner(-1,1));
 }
 const auto& heights=session.terrain().heights;
 auto ground=[&](std::size_t i,double x){
  return Vec{x*session.scale(),heights[2*i],double(i)*.25*session.scale()};
 };
 for(std::size_t i=0;i<128&&2*i+2<heights.size();++i)
  quad(ground(i,0),ground(i,10),ground(i+1,10),ground(i+1,0));
 draws.push_back({unsigned(mesh->parts.size()),0,unsigned(order.size())});
 const auto& idx=mesh->indices;
 for(unsigned i=0;i<mesh->parts.size();++i){
  const auto& part=mesh->parts[i];
  const bool translucent=part.alpha==GlbAlpha::Blend;
  if(!translucent){
   draws.push_back({i,unsigned(order.size()),part.count});
   order.insert(order.end(),idx.begin()+part.first,idx.begin()+part.first+part.count);
  }
  for(unsigned k=part.first;k<part.first+part.count;k+=3){
   auto& a=verts[idx[k]];auto& b=verts[idx[k+1]];auto& c=verts[idx[k+2]];
   const auto normal=QVector3D::crossProduct(b.position-a.position,c.position-a.position);
   a.normal+=normal;b.normal+=normal;c.normal+=normal;
   if(translucent)faces.push_back({QVector3D::dotProduct(a.position+b.position+c.position,xyz(view.eye)),i,k});
  }
 }
 for(auto& v:verts)v.normal.normalize();
 opaque=unsigned(draws.size());
 // Sort across all hair primitives, preserving authored order on ties.
 std::stable_sort(faces.begin(),faces.end(),[](Face a,Face b){return a.depth<b.depth;});
 for(auto face:faces){
  if(draws.back().part!=face.part)draws.push_back({face.part,unsigned(order.size()),0});
  draws.back().count+=3;
  order.insert(order.end(),idx.begin()+face.first,idx.begin()+face.first+3);
 }
}

void Resources::upload(QRhiResourceUpdateBatch& batch,QRhi& r,const View& view,float scale){
 if(!uploaded){
  QImage white(1,1,QImage::Format_RGBA8888);white.fill(Qt::white);
  batch.uploadTexture(images.front().texture.get(),white);
  for(std::size_t i=0;i<mesh->textures.size();++i)
   batch.uploadTexture(images[i+1].texture.get(),mesh->textures[i].image.convertToFormat(QImage::Format_RGBA8888));
  for(std::size_t i=0;i<materials.size();++i){
   const bool receiver=i==mesh->parts.size();
   const auto part=receiver?GlbPart{}:mesh->parts[i];
   const MaterialData data{part.base,{part.metallic,part.roughness,part.maps[2]<0?0.f:part.normal_scale,part.occlusion},
    {part.emission[0],part.emission[1],part.emission[2],0},
    {float(part.alpha),part.cutoff,float(part.two_sided),float(receiver)}};
   batch.updateDynamicBuffer(materials[i].data.get(),0,sizeof(data),&data);
  }
  uploaded=true;
 }
 batch.updateDynamicBuffer(vertices.get(),0,quint32(verts.size()*sizeof(Vertex)),verts.data());
 batch.updateDynamicBuffer(indices.get(),0,quint32(order.size()*sizeof(unsigned)),order.data());
 const float angle=float(view.sun_degrees)*std::numbers::pi_v<float>/180.f;
 const auto sun=QVector3D(std::sin(angle),1.18f,std::cos(angle)).normalized();
 const auto right=QVector3D::crossProduct({0,1,0},sun).normalized();
 QMatrix4x4 light,camera;
 light.setRow(0,{right/2.4f,0});
 light.setRow(1,{QVector3D::crossProduct(sun,right)/2.4f,0});
 light.setRow(2,{-sun/6.f,0});
 const float px=2.f*scale*float(view.pixels);
 camera.setRow(0,{xyz(view.right)*(px/float(view.size.width())),0});
 camera.setRow(1,{xyz(view.up)*(px/float(view.size.height())),-.04f});
 const auto eye=xyz(view.eye);
 camera.setRow(2,{-eye/10.f,0});
 SceneData scene{{},{},{eye.x(),eye.y(),eye.z(),0},{sun.x(),sun.y(),sun.z(),0},
    {1.f/float(shadow.color->pixelSize().width()),r.isYUpInFramebuffer()?1.f:-1.f,float(view.textures),float(view.shadows)}};
 std::memcpy(scene.light,light.constData(),sizeof(scene.light));
 const auto update=[&](Target& target,const QMatrix4x4& transform){
  const auto mvp=r.clipSpaceCorrMatrix()*transform;
  std::memcpy(scene.mvp,mvp.constData(),sizeof(scene.mvp));
  batch.updateDynamicBuffer(target.scene.get(),0,sizeof(scene),&scene);
 };
 update(shadow,light);update(lit,camera);
}

void Resources::draw(QRhiCommandBuffer& cb,Target& target,Pipeline& pipeline,unsigned first,unsigned end)const{
 if(first>=end)return;
 const auto size=target.color->pixelSize();
 cb.setGraphicsPipeline(&pipeline);
 cb.setViewport({0,0,float(size.width()),float(size.height())});
 const QRhiCommandBuffer::VertexInput input(vertices.get(),0);
 cb.setVertexInput(0,1,&input,indices.get(),0,QRhiCommandBuffer::IndexUInt32);
 for(unsigned i=first;i<end;++i){
  const auto& d=draws[i];
  if(!d.count)continue;
  const auto& material=materials[d.part];
  cb.setShaderResources((&target==&shadow?material.shadow:material.lit).get());
  cb.drawIndexed(d.count,1,d.first);
 }
}
}

struct CharacterGpu::Device {
 Ptr<QOffscreenSurface> surface;
 Ptr<QRhi> rhi;
 Ptr<Resources> resources;
 Device(){
#ifdef Q_OS_WIN
  QRhiD3D11InitParams params;
  rhi.reset(QRhi::create(QRhi::D3D11,&params));
  if(!rhi)rhi.reset(QRhi::create(QRhi::D3D11,&params,QRhi::PreferSoftwareRenderer));
#else
  if(QGuiApplication::platformName()=="offscreen"&&qEnvironmentVariableIsEmpty("DISPLAY"))return;
  QRhiGles2InitParams params;
  params.format.setVersion(3,3);
  params.format.setProfile(QSurfaceFormat::CoreProfile);
  surface.reset(QRhiGles2InitParams::newFallbackSurface(params.format));
  params.fallbackSurface=surface.get();
  if(surface&&surface->isValid())rhi.reset(QRhi::create(QRhi::OpenGLES2,&params));
#endif
 }
};

CharacterGpu::CharacterGpu()=default;
CharacterGpu::~CharacterGpu()=default;
QString CharacterGpu::backend()const{
 return device_&&device_->rhi?QString::fromLatin1(device_->rhi->backendName()):QString{};
}
QString CharacterGpu::adapter()const{
 return device_&&device_->rhi?QString::fromUtf8(device_->rhi->driverInfo().deviceName):QString{};
}

QImage CharacterGpu::render(const CharacterSession& session,const std::shared_ptr<const GlbMesh>& mesh,
                            const std::vector<Vec>& points,const View& view){
 if(!mesh||mesh->parts.empty()||points.size()!=mesh->positions.size()||view.size.isEmpty()||
    mesh->parts.size()>2048||mesh->textures.size()>512)return {};
 if(!device_)device_=std::make_unique<Device>();
 if(!device_->rhi)return {};
 auto& r=*device_->rhi;
 auto& res=device_->resources;
 QSize size=view.size;
 if(size.width()>2048||size.height()>2048)size.scale(2048,2048,Qt::KeepAspectRatio);
 if(!res||res->mesh!=mesh||res->lit.color->pixelSize()!=size){
  // Multiple samplers may alias one decoded image. Bound the actual
  // upload size separately from the GLB reader's decoded pixel budget.
  std::size_t pixels=0;
  for(const auto& texture:mesh->textures){
   pixels+=std::size_t(texture.image.width())*std::size_t(texture.image.height());
   if(pixels>32000000)return {};
  }
  res=std::make_unique<Resources>();
  res->mesh=mesh;
  if(!res->create(r,size)){res.reset();return {};}
 }
 res->prepare(session,points,view);
 QRhiCommandBuffer* cb=nullptr;
 if(r.beginOffscreenFrame(&cb)!=QRhi::FrameOpSuccess){device_.reset();return {};}
 auto* batch=r.nextResourceUpdateBatch();
 res->upload(*batch,r,view,float(session.scale()));
 const unsigned count=unsigned(res->draws.size());
 cb->beginPass(res->shadow.target.get(),Qt::white,{1.f,0},batch);
 if(view.shadows)res->draw(*cb,res->shadow,*res->caster,1,count);
 cb->endPass();
 cb->beginPass(res->lit.target.get(),Qt::transparent,{1.f,0});
 res->draw(*cb,res->lit,*res->solid,0,res->opaque);
 res->draw(*cb,res->lit,*res->blend,res->opaque,count);
 QRhiReadbackResult result;
 auto* read=r.nextResourceUpdateBatch();
 read->readBackTexture(QRhiReadbackDescription(res->lit.color.get()),&result);
 cb->endPass(read);
 if(r.endOffscreenFrame()!=QRhi::FrameOpSuccess){device_.reset();return {};}
 if(result.data.size()!=size.width()*size.height()*4)return {};
 const QImage frame(reinterpret_cast<const uchar*>(result.data.constData()),size.width(),size.height(),
                    QImage::Format_RGBA8888_Premultiplied);
 return r.isYUpInFramebuffer()?frame.flipped(Qt::Vertical):frame.copy();
}
}
