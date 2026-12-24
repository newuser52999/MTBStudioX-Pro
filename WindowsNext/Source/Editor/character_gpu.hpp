#pragma once
#include "secondary_motion.hpp"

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
 struct Skin {
  const LiveMesh& mesh;
  const LiveMesh::Frame& pose;
  const SecondaryMotion& motion;
 };
 bool hardware()const;
 // Optional capture reads back world positions only in validation runs.
 QImage render(const CharacterSession&,const Skin&,const View&,std::vector<LiveMesh::Vec>* capture=nullptr);
 QString backend()const;
 QString adapter()const;
 QImage render(const CharacterSession&,const std::shared_ptr<const GlbMesh>&,
               const std::vector<LiveMesh::Vec>&,const View&);
private:
 QImage render_frame(const CharacterSession&,const std::shared_ptr<const GlbMesh>&,
                     const std::vector<LiveMesh::Vec>&,const View&,const Skin*,std::vector<LiveMesh::Vec>*);
 struct Device;
 std::unique_ptr<Device> device_;
};
}
