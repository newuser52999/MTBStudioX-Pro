#pragma once

#include "glb_mesh.hpp"
#include <QPainter>

namespace mtb::editor {

// Shared software depth buffer. Supply reciprocal camera distance for the
// perspective model view, or leave it at one in the orthographic live view.
class GlbSurface {
public:
 struct Screen {double x,y,z,inv_w=1;};
 explicit GlbSurface(QSize viewport);
 bool triangle(const GlbMesh&,std::size_t face,Screen a,Screen b,Screen c,double intensity,bool textures=true);
 bool present(QPainter& painter)const;
private:
 QSize viewport_;
 double factor_;
 QImage image_;
 std::vector<double> depths_;
 std::size_t budget_=32'000'000;
 bool drawn_=false;
};
}
