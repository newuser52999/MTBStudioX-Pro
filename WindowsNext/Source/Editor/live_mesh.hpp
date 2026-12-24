#pragma once

#include "glb_mesh.hpp"
#include "character_session.hpp"
#include "mtbx/character/character_mesh.hpp"
#include <memory>
#include <optional>
#include <span>

namespace mtb::editor {

// A binding owns its immutable GLB. All joint lookup and bind-space fitting
// happens once, independently of playback, camera and frame rate.
class LiveMesh {
public:
 using Vec=mtbx::procgen::Vec3;
 struct Playback {
  int clip=-1;
  double seconds=0;
  std::vector<std::optional<float>> overrides;
 };
 struct Frame {
  mtbx::character::CharacterPose pose;
  std::vector<float> weights;
 };
 bool evaluate(const CharacterSession&,const Playback&,Frame&)const;
 bool bind(std::shared_ptr<const GlbMesh> mesh,const CharacterSession& session);
 bool deform(const mtbx::character::CharacterPose& pose,std::vector<Vec>& output,std::span<const float> weights={})const;
 const auto& asset()const{return source_;}
 const GlbMesh* source()const{return source_.get();}
 const QString& status()const{return status_;}
 // The compute and CPU paths consume identical fitted offsets.
 struct MorphOffset {unsigned target;std::array<QVector3D,4> offsets;};
 struct Vertex {
  mtbx::character::SkinInfluence skin;
  std::array<Vec,4> offsets{};
  unsigned first=0,count=0;
 };
 const auto& vertices()const{return vertices_;}
 const auto& deltas()const{return morphs_;}
 std::uint64_t generation()const{return generation_;}
 bool position(unsigned index,const mtbx::character::CharacterPose&,std::span<const float>,Vec&)const;
private:
 std::uint64_t generation_=0;
 struct Binding {int joint;QQuaternion basis,axes;};
 std::vector<Binding> bindings_;
 std::vector<MorphOffset> morphs_;
 float units_=1;
 std::shared_ptr<const GlbMesh> source_;
 QString status_;
 std::vector<Vertex> vertices_;
};
}
