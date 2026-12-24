#pragma once
#include "secondary_motion.hpp"
#include <rhi/qrhi.h>

namespace mtb::editor {

// Private to the RHI renderer. One fitted stream per binding and one
// adjacency list per asset. No position readback during normal playback.
class CharacterCompute {
public:
 bool create(QRhi&,QRhiBuffer& output,const LiveMesh&);
 bool prepare(const LiveMesh&,const LiveMesh::Frame&,const SecondaryMotion&,LiveMesh::Vec origin,double scale);
 void dispatch(QRhiCommandBuffer&,QRhiResourceUpdateBatch&);
private:
 using Buffer=std::unique_ptr<QRhiBuffer>;
 struct Kernel {
  std::unique_ptr<QRhiShaderResourceBindings> bindings;
  std::unique_ptr<QRhiComputePipeline> pipeline;
  bool create(QRhi&,const QString&,std::initializer_list<QRhiShaderResourceBinding>);
  void run(QRhiCommandBuffer&,int groups,QRhiResourceUpdateBatch* batch=nullptr);
 };
 struct Uniforms {
  float matrices[52][16];
  float weights[1024];
  float parameters[4];
 };
 Uniforms pose_{};
 Buffer uniform_,bind_,motion_,position_,topology_;
 Kernel skin_,normals_;
 std::vector<std::array<unsigned,2>> links_;
 std::vector<QVector4D> rest_,shift_;
 std::uint64_t generation_=0;
 unsigned count_=0;
};
}
