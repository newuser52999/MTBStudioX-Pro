#include "character_compute.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <QFile>
#include <algorithm>
#include <cmath>

namespace mtb::editor {
namespace {
using Binding=QRhiShaderResourceBinding;
using Vec=LiveMesh::Vec;
namespace rt=mtbx::character;
QVector4D pack(Vec v,float w=0){return {float(v.x),float(v.y),float(v.z),w};}
}

bool CharacterCompute::Kernel::create(QRhi& r,const QString& name,std::initializer_list<Binding> layout){
 QFile file(":/shaders/"+name+".comp.qsb");
 if(!file.open(QIODevice::ReadOnly))return false;
 auto shader=QShader::fromSerialized(file.readAll());
 if(!shader.isValid())return false;
 bindings.reset(r.newShaderResourceBindings());
 bindings->setBindings(layout);
 if(!bindings->create())return false;
 pipeline.reset(r.newComputePipeline());
 pipeline->setShaderStage({QRhiShaderStage::Compute,shader});
 pipeline->setShaderResourceBindings(bindings.get());
 return pipeline->create();
}
void CharacterCompute::Kernel::run(QRhiCommandBuffer& cb,int groups,QRhiResourceUpdateBatch* batch){
 cb.beginComputePass(batch);
 cb.setComputePipeline(pipeline.get());
 cb.setShaderResources(bindings.get());
 cb.dispatch(groups,1,1);
 cb.endComputePass();
}

bool CharacterCompute::create(QRhi& r,QRhiBuffer& output,const LiveMesh& mesh){
 static_assert(sizeof(QVector4D)==16&&sizeof(Uniforms)==7440);
 count_=unsigned(mesh.vertices().size());
 const auto& indices=mesh.source()->indices;
 // For each vertex store the two other corners of each incident triangle
 // in winding order. This requires no floating point atomics or CPU normals.
 links_.resize(1+count_+indices.size());
 links_[0][0]=count_;
 for(auto i:indices)++links_[i+1][1];
 unsigned cursor=1+count_;
 for(unsigned i=1;i<=count_;++i){
  links_[i][0]=cursor;cursor+=links_[i][1];links_[i][1]=0;
 }
 for(unsigned i=0;i<indices.size();i+=3)for(unsigned k=0;k<3;++k){
  auto& range=links_[indices[i+k]+1];
  links_[range[0]+range[1]++]={indices[i+(k+1)%3],indices[i+(k+2)%3]};
 }
 const auto storage=[&](Buffer& b,std::size_t size){
  b.reset(r.newBuffer(QRhiBuffer::Static,QRhiBuffer::StorageBuffer,quint32(size)));
  return b->create();
 };
 uniform_.reset(r.newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,sizeof(Uniforms)));
 if(!uniform_->create()||!storage(bind_,(7*count_+4*mesh.deltas().size())*16)||
    !storage(motion_,(count_+1)*16)||!storage(position_,count_*16)||!storage(topology_,links_.size()*8))return false;
 constexpr auto stage=Binding::ComputeStage;
 return skin_.create(r,"skin",{Binding::uniformBuffer(0,stage,uniform_.get()),
  Binding::bufferLoad(1,stage,bind_.get()),Binding::bufferLoad(2,stage,motion_.get()),
  Binding::bufferStore(3,stage,position_.get())})&&
  normals_.create(r,"normals",{Binding::bufferLoad(0,stage,topology_.get()),
  Binding::bufferLoad(1,stage,position_.get()),Binding::bufferStore(2,stage,&output)});
}

bool CharacterCompute::prepare(const LiveMesh& mesh,const LiveMesh::Frame& frame,
                               const SecondaryMotion& sim,Vec origin,double scale){
 if(frame.pose.world.size()!=52||frame.weights.size()!=mesh.source()->morphs.size()||
    frame.weights.size()>1024||!(scale>0)||sim.particles().size()>count_)return false;
 const double inv=1/scale;
 // Do not retain stale offsets after rebinding the same GLB at a new size.
 if(generation_!=mesh.generation()||shift_.size()!=sim.particles().size()+1){
  generation_=mesh.generation();
  rest_.assign(count_*7+mesh.deltas().size()*4,{});
  for(unsigned i=0;i<count_;++i){
   const auto& v=mesh.vertices()[i];
   auto* dst=rest_.data()+7*i;
   for(int k=0;k<4;++k){
    const auto j=std::size_t(k);
    dst[0][k]=float(v.skin.joints[j]);dst[1][k]=float(v.skin.weights[j]);
    dst[3+k]=pack(v.offsets[j]);
   }
   dst[2]={float(count_*7+v.first*4),float(v.count),0,0};
  }
  unsigned index=count_*7;
  for(const auto& delta:mesh.deltas())
   for(const auto& d:delta.offsets)rest_[index++]={d,float(delta.target)};
  shift_.resize(sim.particles().size()+1);
  unsigned i=0;
  for(const auto& p:sim.particles())rest_[7*p.vertex+2].setZ(float(++i));
 }
 unsigned i=0;
 for(const auto& p:sim.particles())shift_[++i]=pack(rt::ik_sub(p.position,p.target))*float(inv);
 for(unsigned j=0;j<52;++j){
  const auto& joint=frame.pose.world[j];
  auto* m=pose_.matrices[j];
  const auto column=[&](unsigned c,Vec v){
   m[c*4]=float(v.x*inv);m[c*4+1]=float(v.y*inv);m[c*4+2]=float(v.z*inv);m[c*4+3]=c==3?1.f:0.f;
  };
  column(0,rt::rotate(joint.rotation,{joint.scale.x,0,0}));
  column(1,rt::rotate(joint.rotation,{0,joint.scale.y,0}));
  column(2,rt::rotate(joint.rotation,{0,0,joint.scale.z}));
  column(3,rt::ik_sub(joint.position,origin));
 }
 if(!std::all_of(frame.weights.begin(),frame.weights.end(),[](float w){return std::isfinite(w);}))return false;
 std::copy(frame.weights.begin(),frame.weights.end(),pose_.weights);
 pose_.parameters[0]=float(count_);
 return true;
}

void CharacterCompute::dispatch(QRhiCommandBuffer& cb,QRhiResourceUpdateBatch& batch){
 if(!links_.empty()){batch.uploadStaticBuffer(topology_.get(),links_.data());links_.clear();}
 if(!rest_.empty()){batch.uploadStaticBuffer(bind_.get(),rest_.data());rest_.clear();}
 batch.uploadStaticBuffer(motion_.get(),0,quint32(shift_.size()*16),shift_.data());
 batch.updateDynamicBuffer(uniform_.get(),0,sizeof(pose_),&pose_);
 const int groups=int((count_+63)/64);
 skin_.run(cb,groups,&batch);
 normals_.run(cb,groups);
}
}
