#pragma once
#include "live_mesh.hpp"

namespace mtb::editor {

// Render on the widget thread. Input is the final world-space pose including
// morphs, IK and physics. The output composites over the editor's world grid.
class CharacterGpu {
public:
 struct View {
  QSize size;
  LiveMesh::Vec target,right,up,eye;
  double pixels;
  int sun_degrees=-38;
  bool textures=true,shadows=true;
 };
 CharacterGpu();
 ~CharacterGpu();
 QString backend()const;
 QString adapter()const;
 QImage render(const CharacterSession&,const std::shared_ptr<const GlbMesh>&,
               const std::vector<LiveMesh::Vec>&,const View&);
private:
 struct Device;
 std::unique_ptr<Device> device_;
};
}
