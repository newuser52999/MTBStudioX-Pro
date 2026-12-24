#pragma once
#include "live_mesh.hpp"

namespace mtb::editor {

// Position-based dynamics for explicitly marked GLB primitives. The skinned
// body is kinematic, so the solver cannot pull planted feet away from IK.
class SecondaryMotion {
public:
 using Vec=LiveMesh::Vec;
 struct Particle {
  unsigned vertex;
  GlbMotion kind;
  double mobility;
  Vec target{},position{},previous{};
 };
 bool update(const CharacterSession&,const LiveMesh&,const LiveMesh::Frame&);
 void apply(std::vector<Vec>& points)const;
 const auto& particles()const{return particles_;}
 void reset(){tick_=-1;}
private:
 void bind(const LiveMesh&);
 struct Edge {unsigned a,b;double length;};
 std::vector<Particle> particles_;
 std::vector<Edge> edges_;
 std::uint64_t generation_=0;
 int tick_=-1;
 CharacterSession::Scene scene_{};
};
}
