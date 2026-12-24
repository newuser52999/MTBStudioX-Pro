#pragma once

#include "glb_mesh.hpp"
#include "character_session.hpp"
#include "mtbx/character/character_mesh.hpp"
#include <memory>

namespace mtb::editor {

// A binding owns its immutable GLB. All joint lookup and bind-space fitting
// happens once, independently of playback, camera and frame rate.
class LiveMesh {
public:
 using Vec=mtbx::procgen::Vec3;
 bool bind(std::shared_ptr<const GlbMesh> mesh,const CharacterSession& session);
 bool deform(const mtbx::character::CharacterPose& pose,std::vector<Vec>& output)const;
 const GlbMesh* source()const{return source_.get();}
 const QString& status()const{return status_;}
private:
 struct Vertex {
  mtbx::character::SkinInfluence skin;
  std::array<Vec,4> offsets{};
 };
 std::shared_ptr<const GlbMesh> source_;
 QString status_;
 std::vector<Vertex> vertices_;
};
}
